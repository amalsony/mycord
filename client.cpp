#include "protocol.hpp"
#include "socket.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <thread>

namespace {

using mycord::Message;
using mycord::MessageType;
using mycord::Socket;

constexpr std::string_view red = "\033[31m";
constexpr std::string_view gray = "\033[90m";
constexpr std::string_view reset = "\033[0m";

static_assert(std::atomic<bool>::is_always_lock_free);
std::atomic<bool> interrupted{false};

struct Options {
    std::string host = "127.0.0.1";
    std::string port = "8080";
    bool quiet = false;
    bool help = false;
};

void print_help() {
    std::cout << "usage: ./client [-h] [--port PORT] [--ip IP | --domain DOMAIN] [--quiet]\n"
                 "  --port PORT      server port (default 8080)\n"
                 "  --ip IP          IPv4 address (default 127.0.0.1)\n"
                 "  --domain DOMAIN  resolve an IPv4 address for DOMAIN\n"
                 "  --quiet          disable mention highlighting and alerts\n";
}

Options parse_arguments(int argc, char* argv[]) {
    Options options;
    bool ip_given = false;
    bool domain_given = false;

    for (int i = 1; i < argc; ++i) {
        const std::string_view flag = argv[i];
        if (flag == "-h" || flag == "--help") {
            options.help = true;
            return options;
        }

        if (flag == "--quiet") {
            options.quiet = true;
        } else if (flag == "--port" && i + 1 < argc) {
            options.port = argv[++i];
        } else if (flag == "--ip" && i + 1 < argc) {
            options.host = argv[++i];
            ip_given = true;
        } else if (flag == "--domain" && i + 1 < argc) {
            options.host = argv[++i];
            domain_given = true;
        } else {
            throw std::invalid_argument("Invalid argument");
        }
    }

    if (ip_given && domain_given) {
        throw std::invalid_argument("Cannot specify both --domain and --ip");
    }
    return options;
}

bool is_ascii_alphanumeric(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

std::string get_system_username() {
    const char* user = std::getenv("USER");
    if (user == nullptr || user[0] == '\0') {
        throw std::runtime_error("Username is empty");
    }

    const std::string username(user);
    if (username.size() >= mycord::username_size ||
        !std::all_of(username.begin(), username.end(), is_ascii_alphanumeric)) {
        throw std::runtime_error("Username contains invalid characters");
    }
    return username;
}

void request_stop(int) {
    interrupted.store(true, std::memory_order_relaxed);
}

void set_signal_handler(int signal_number, void (*handler)(int)) {
    struct sigaction action {};
    action.sa_handler = handler;
    sigemptyset(&action.sa_mask);
    if (sigaction(signal_number, &action, nullptr) == -1) {
        throw std::system_error(errno, std::generic_category(), "Set signal handler");
    }
}

std::string format_timestamp(std::uint32_t timestamp) {
    const auto seconds = static_cast<std::time_t>(timestamp);
    std::tm local{};
    char formatted[32];
    if (localtime_r(&seconds, &local) == nullptr ||
        std::strftime(formatted, sizeof(formatted), "%Y-%m-%d %H:%M:%S", &local) == 0) {
        return std::to_string(timestamp);
    }
    return formatted;
}

void print_chat_text(std::string_view text, const std::string& mention, bool quiet) {
    if (!quiet) {
        auto match = text.find(mention);
        while (match != std::string_view::npos) {
            std::cout << text.substr(0, match) << '\a' << red << mention << reset;
            text.remove_prefix(match + mention.size());
            match = text.find(mention);
        }
    }
    std::cout << text;
}

void display_message(const Message& message, const std::string& mention, bool quiet) {
    switch (message.type) {
        case MessageType::received:
            std::cout << '[' << format_timestamp(message.timestamp) << "] "
                      << message.username << ": ";
            print_chat_text(message.text, mention, quiet);
            break;
        case MessageType::system:
            std::cout << gray << "[SYSTEM] " << message.text << reset;
            break;
        case MessageType::disconnect:
            std::cout << red << "[DISCONNECT] " << message.text << reset;
            break;
        default:
            return;
    }
    std::cout << '\n' << std::flush;
}

bool validate_message(std::string_view line) {
    const std::size_t len = line.size();
    if (len == 0) {
        std::cerr << "Message cannot be empty\n";
        return false;
    }
    if (len >= mycord::message_size) {
        std::cerr << "Message too long (max 1023)\n";
        return false;
    }
    for (std::size_t i = 0; i < len; ++i) {
        if (!std::isprint(static_cast<unsigned char>(line[i]))) {
            std::cerr << "Message contains invalid characters\n";
            return false;
        }
    }
    return true;
}

void receive_messages(const Socket& socket, const std::string& mention, bool quiet,
                      std::atomic<bool>& receiver_done) {
    while (const auto frame = socket.receive_frame()) {
        const auto message = mycord::decode(*frame);
        if (message.type == MessageType::disconnect) {
            receiver_done = true;
            display_message(message, mention, quiet);
            return;
        }
        display_message(message, mention, quiet);
    }
}

void send_console_messages(const Socket& socket, const std::atomic<bool>& receiver_done) {
    std::string line;
    while (!interrupted && !receiver_done) {
        const bool read_line = static_cast<bool>(std::getline(std::cin, line));
        if (interrupted || receiver_done) {
            return;
        }
        if (!read_line) {
            if (std::cin.bad() || !std::cin.eof()) {
                socket.send_frame(mycord::encode({MessageType::logout, 0, {}, {}}));
                throw std::runtime_error("Read input failed");
            }
            return;
        }
        if (validate_message(line)) {
            socket.send_frame(mycord::encode({MessageType::send, 0, {}, line}));
        }
    }
}

void run_session(const Socket& socket, const std::string& username, bool quiet) {
    socket.send_frame(mycord::encode({MessageType::login, 0, username, {}}));
    const std::string mention = "@" + username;
    std::atomic<bool> receiver_done{false};
    std::atomic<bool> shutting_down{false};
    std::exception_ptr receive_error;

    std::thread receiver([&] {
        try {
            receive_messages(socket, mention, quiet, receiver_done);
        } catch (...) {
            if (!shutting_down) {
                receive_error = std::current_exception();
            }
        }
        receiver_done = true;
    });

    std::exception_ptr input_error;
    try {
        send_console_messages(socket, receiver_done);
        if (!receiver_done) {
            socket.send_frame(mycord::encode({MessageType::logout, 0, {}, {}}));
        }
    } catch (...) {
        input_error = std::current_exception();
    }

    shutting_down = true;
    socket.shutdown();
    receiver.join();

    if (receive_error) {
        std::rethrow_exception(receive_error);
    }
    if (input_error) {
        std::rethrow_exception(input_error);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        const auto options = parse_arguments(argc, argv);
        if (options.help) {
            print_help();
            return 0;
        }

        const auto username = get_system_username();
        set_signal_handler(SIGINT, request_stop);
        set_signal_handler(SIGTERM, request_stop);
        set_signal_handler(SIGPIPE, SIG_IGN);
        const Socket socket(options.host, options.port);
        run_session(socket, username, options.quiet);
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
