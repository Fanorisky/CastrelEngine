// Backend of `rook build|run --target web`: packs bytecode with the prebuilt browser runtime.
#include "../pack.hpp"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <mutex>
#include <regex>
#include <thread>
#include <vector>
#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

using namespace castrel::tools;

namespace {
fs::path runtime() {
    return runtimePath("CASTREL_WEB_RUNTIME", CASTREL_WEB_DATA);
}
std::string runtimeProblem(const fs::path& path) {
    const auto built = runtimeVersion(path);
    if (built.empty()) return "this SDK was built without it, run tools/web-runtime.sh";
    if (built != CASTREL_VERSION)
        return "it is for Castrel " + built + ", expected " CASTREL_VERSION;
    if (!fs::is_regular_file(path / "index.html")) return "it has no index.html";
    return {};
}

struct Config {
    std::string title;
    fs::path icon;
};
Config configure(const Json& project) {
    const auto& raw = project.at("config");
    auto fail = [](const std::string& message) {
        throw std::runtime_error("rook.json platforms.web: " + message);
    };
    for (auto& [key, value] : raw.items()) {
        if (key != "title" && key != "icon") fail("unknown field '" + key + "'");
        if (!value.is_string() || value.get_ref<const std::string&>().empty())
            fail("'" + key + "' must be a non-empty string");
    }
    Config config{raw.value("title", project.at("name").get<std::string>()), {}};
    if (raw.contains("icon")) {
        config.icon = projectIcon(project, raw.at("icon").get<std::string>());
        if (config.icon.empty()) fail("'icon' must be a PNG file inside the project");
    }
    return config;
}

std::string escapeHtml(const std::string& value) {
    std::string out;
    for (char c : value) {
        if (c == '&')
            out += "&amp;";
        else if (c == '<')
            out += "&lt;";
        else
            out += c;
    }
    return out;
}

void pack(const Json& project, const fs::path& bytecode, const fs::path& output) {
    Pack pack;
    pack.addFile("game.rbc", bytecode);
    if (project.contains("tests")) {
        std::string tests;
        for (auto& test : project.at("tests"))
            tests += std::to_string(test.at("function").get<int>()) + "\n";
        pack.add("tests.txt", tests);
    }
    pack.addAssets(file(project.at("assets").get<std::string>()));
    const bool release = project.value("release", false);
    if (release) pack.prepare(project, castrel::BlockFamily::Phone);
    pack.save(output);
    if (release) pack.report();
}

fs::path package(const Json& project, const fs::path& stage) {
    const auto source = runtime();
    if (const auto problem = runtimeProblem(source); !problem.empty())
        throw std::runtime_error("the Castrel web runtime is missing: " + problem);
    const auto config = configure(project);
    auto output = file(project.at("output").get<std::string>());
    if (output.empty()) output = file(project.at("root").get<std::string>()) / "out/web";
    if (fs::exists(output) &&
        (!fs::is_directory(output) ||
         (!fs::is_empty(output) && !fs::is_regular_file(output / "game.data"))))
        throw std::runtime_error("the output must be a new directory or an earlier web build: " +
                                 text(output));

    auto page = read(source / "index.html");
    const auto begin = page.find("<title>"), end = page.find("</title>");
    if (begin == std::string::npos || end == std::string::npos || end < begin)
        throw std::runtime_error("the runtime's index.html has no title");
    page.replace(begin, end - begin, "<title>" + escapeHtml(config.title));
    if (!config.icon.empty())
        page.insert(page.find("</title>") + 8, "\n<link rel=\"icon\" href=\"icon.png\">");

    // An invalid shader must not leave half a build.
    pack(project, stage / "game.rbc", stage / "game.data");
    Json sizes;
    for (const auto& name : {"index.wasm", "index.compat.wasm"})
        if (fs::exists(source / name)) sizes[name] = fs::file_size(source / name);
    sizes["game.data"] = fs::file_size(stage / "game.data");
    page.insert(page.find("</title>") + 8,
                "\n<script>var castrelSizes = " + sizes.dump() + "</script>");

    fs::create_directories(output);
    for (auto& item : fs::directory_iterator(source)) {
        const auto name = item.path().filename();
        if (name != "runtime.json" && name != "index.html")
            fs::copy(item.path(), output / name,
                     fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
    if (config.icon.empty())
        fs::remove(output / "icon.png");
    else
        fs::copy_file(config.icon, output / "icon.png", fs::copy_options::overwrite_existing);
    fs::copy_file(stage / "game.data", output / "game.data", fs::copy_options::overwrite_existing);
    write(output / "index.html", page);
    return output;
}

#if defined(_WIN32)
using Socket = SOCKET;
constexpr Socket invalid = INVALID_SOCKET;
void closeSocket(Socket socket) {
    closesocket(socket);
}
constexpr int sendFlags = 0;
#else
using Socket = int;
constexpr Socket invalid = -1;
void closeSocket(Socket socket) {
    close(socket);
}
#if defined(MSG_NOSIGNAL)
constexpr int sendFlags = MSG_NOSIGNAL;
#else
constexpr int sendFlags = 0;
#endif
#endif

// Serves one finished build. Only files listed at startup can be requested.
class Server {
    Socket listener = invalid;
    std::map<std::string, std::string> files;
    std::vector<std::string> tests;
    std::mutex mutex;
    std::condition_variable changed;
    size_t finished = 0;
    int failures = 0;

    // Each page reports its test and gets the number of the next one.
    std::string testDone(const std::string& query, const std::string& error) {
        const std::scoped_lock lock(mutex);
        if (finished == tests.size() || query != "?test=" + std::to_string(finished))
            return {};
        report(error);
        return finished < tests.size() ? std::to_string(finished) : "";
    }
    void report(const std::string& error) {
        if (error.empty())
            std::cout << "PASS " << tests[finished] << std::endl;
        else {
            ++failures;
            std::cerr << "FAIL " << tests[finished] << "\n" << error << std::endl;
        }
        ++finished;
        changed.notify_all();
    }

    static const char* type(const std::string& name) {
        static const std::map<std::string, const char*> types{
            {".html", "text/html; charset=utf-8"}, {".js", "text/javascript; charset=utf-8"},
            {".wasm", "application/wasm"},         {".png", "image/png"},
            {".txt", "text/plain; charset=utf-8"}, {".css", "text/css; charset=utf-8"}};
        const auto found = types.find(fs::path(name).extension().string());
        return found == types.end() ? "application/octet-stream" : found->second;
    }
    static bool sendAll(Socket client, const std::string& data) {
        for (size_t sent = 0; sent < data.size();) {
            const auto size = int(std::min<size_t>(data.size() - sent, 1 << 20));
            const auto n = send(client, data.data() + sent, size, sendFlags);
            if (n <= 0) return false;
            sent += size_t(n);
        }
        return true;
    }
    void answer(Socket client) {
        std::string request;
        char buffer[4096];
        while (request.find("\r\n\r\n") == std::string::npos) {
            const auto n = recv(client, buffer, sizeof buffer, 0);
            if (n <= 0 || request.size() > 65536) return;
            request.append(buffer, size_t(n));
        }
        const auto space = request.find(' ');
        const auto method = request.substr(0, space);
        auto path = request.substr(space + 1, request.find_first_of(" ?\r", space + 1) - space - 1);
        if (method == "POST" && path == "/castrel-test" && !tests.empty()) {
            const auto start = request.find(path) + path.size();
            const auto query = request.substr(start, request.find(' ', start) - start);
            std::smatch length;
            if (!std::regex_search(request, length,
                                   std::regex("\r\ncontent-length: *(\\d{1,5})\r", std::regex::icase)))
                return;
            const auto body = request.find("\r\n\r\n") + 4,
                       end = body + size_t(std::stoi(length[1].str()));
            while (request.size() < end) {
                const auto n = recv(client, buffer, sizeof buffer, 0);
                if (n <= 0) return;
                request.append(buffer, size_t(n));
            }
            const auto next = testDone(query, request.substr(body, end - body));
            sendAll(client, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: " +
                                std::to_string(next.size()) + "\r\nConnection: close\r\n\r\n" + next);
            return;
        }
        if (path == "/") path = "/index.html";
        const auto found = files.find(path);
        const bool known = method == "GET" || method == "HEAD";
        const bool ok = known && found != files.end();
        const std::string body = ok ? found->second : known ? "Not found\n" : "Not supported\n";
        const std::string head = std::string("HTTP/1.1 ") +
                                 (ok      ? "200 OK"
                                  : known ? "404 Not Found"
                                          : "405 Method Not Allowed") +
                                 "\r\nContent-Type: " + (ok ? type(path) : "text/plain") +
                                 "\r\nContent-Length: " + std::to_string(body.size()) +
                                 "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
        if (sendAll(client, head) && method != "HEAD") sendAll(client, body);
    }

  public:
    int port = 0;

    explicit Server(const fs::path& root) {
#if defined(_WIN32)
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
            throw std::runtime_error("cannot start networking");
#endif
        for (auto& name : assetNames(root))
            files["/" + name] = read(root / file(name));
        // The page itself stays the same, so it can be published without the debug panel.
        auto& page = files["/index.html"];
        if (const auto at = page.find("</title>"); at != std::string::npos)
            page.insert(at + 8, "\n<script>globalThis.castrelRun = true</script>");
    }
    // Tries the next ports only when the caller did not ask for a certain one.
    void open(int first, bool exact, bool lan) {
        for (port = first; port < (exact ? first + 1 : first + 20); ++port) {
            listener = socket(AF_INET, SOCK_STREAM, 0);
            if (listener == invalid) break;
#if !defined(_WIN32)
            const int reuse = 1;
            setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
#endif
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_port = htons(uint16_t(port));
            address.sin_addr.s_addr = htonl(lan ? INADDR_ANY : INADDR_LOOPBACK);
            if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0 &&
                listen(listener, 16) == 0)
                return;
            closeSocket(listener);
        }
        throw std::runtime_error("port " + std::to_string(first) +
                                 " is in use, choose another with `-- --port NUMBER`");
    }
    void start(std::vector<std::string> names) {
        tests = std::move(names);
        std::thread([this] { serve(); }).detach();
    }
    int results() {
        std::unique_lock lock(mutex);
        while (finished < tests.size()) {
            const auto before = finished;
            if (!changed.wait_for(lock, std::chrono::minutes(1), [&] { return finished != before; })) {
                std::cerr << "FAIL " << tests[finished]
                          << "\nno answer from the browser for a minute" << std::endl;
                return 1;
            }
        }
        std::cout << finished - size_t(failures) << " passed, " << failures << " failed" << std::endl;
        return failures ? 1 : 0;
    }
    [[noreturn]] void serve() {
        while (true) {
            const auto client = accept(listener, nullptr, nullptr);
            if (client == invalid) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }
            // Browsers open spare connections that stay silent, so none may block another.
#if defined(_WIN32)
            const DWORD timeout = 15000;
#else
            const timeval timeout{15, 0};
#endif
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout),
                       sizeof timeout);
            std::thread([this, client] {
                answer(client);
                closeSocket(client);
            }).detach();
        }
    }
    // The address of the interface that reaches other machines. No packet is sent.
    static std::string lanAddress() {
        const auto probe = socket(AF_INET, SOCK_DGRAM, 0);
        if (probe == invalid) return {};
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(9);
        inet_pton(AF_INET, "192.0.2.1", &address.sin_addr);
        socklen_t size = sizeof address;
        char out[INET_ADDRSTRLEN] = "";
        if (connect(probe, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0 &&
            getsockname(probe, reinterpret_cast<sockaddr*>(&address), &size) == 0)
            inet_ntop(AF_INET, &address.sin_addr, out, sizeof out);
        closeSocket(probe);
        return out;
    }
};

int doctor() {
    const auto path = runtime();
    const auto problem = runtimeProblem(path);
    std::cout << (problem.empty() ? "ok       " : "MISSING  ")
              << "Castrel web runtime: " << (problem.empty() ? text(path) : problem) << "\n";
    if (problem.empty()) std::cout << "Ready to build and run browser games.\n";
    return problem.empty() ? 0 : 1;
}

int run(const std::vector<std::string>& args) {
    if (args.size() == 1 && args[0] == "doctor") return doctor();
    if (args.size() < 2 || (args[0] != "build" && args[0] != "run"))
        throw std::runtime_error("use `rook build --target web`, `rook run --target web` "
                                 "or `rook doctor web`");
    const bool running = args[0] == "run";
    int port = 0;
    bool browser = true, lan = false;
    for (size_t i = 2; i < args.size(); ++i) {
        if (running && args[i] == "--port" && i + 1 < args.size()) {
            const auto& value = args[++i];
            if (value.empty() || value.size() > 5 ||
                !std::ranges::all_of(value, [](char c) { return c >= '0' && c <= '9'; }) ||
                (port = std::stoi(value)) < 1 || port > 65535)
                throw std::runtime_error("--port must be 1 to 65535");
        } else if (running && args[i] == "--no-open")
            browser = false;
        else if (running && args[i] == "--lan")
            lan = true;
        else
            throw std::runtime_error("unexpected web option: " + args[i]);
    }
    const auto stage = file(args[1]);
    auto project = Json::parse(read(stage / "project.json"));
    if (project.at("format") != 1)
        throw std::runtime_error("unsupported Rook version for this SDK");
    if (project.value("watch", false))
        throw std::runtime_error("--watch works on this computer and with --target android");
    if (project.value("native", false))
        throw std::runtime_error("--native works on this computer and with --target android");
    if (!project.at("plugins").empty())
        throw std::runtime_error("this game uses native plugins (" +
                                 project.at("plugins")[0].get<std::string>() +
                                 "), which need Emscripten. Build it with web/build.sh.");
    const bool testing = project.contains("tests");
    if (testing) project["output"] = text(stage / "web");
    const auto output = package(project, stage);
    if (!testing) std::cout << text(output) << std::endl;
    if (!running) return 0;

    Server server(output);
    server.open(port ? port : 8000, port != 0, lan);
    auto url = "http://127.0.0.1:" + std::to_string(server.port) + "/";
    if (testing) {
        std::vector<std::string> names;
        for (auto& test : project.at("tests"))
            names.push_back(test.at("name").get<std::string>());
        server.start(std::move(names));
        url += "?test=0";
        std::cout << "Testing at " << url << std::endl;
        if (browser && !SDL_OpenURL(url.c_str()))
            std::cout << "Open the address in a browser." << std::endl;
        // Threads that still answer the browser must not outlive the server.
        const int code = server.results();
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        std::fflush(nullptr);
        std::_Exit(code);
    }
    std::cout << "Playing at " << url << "\n";
    if (lan) {
        const auto address = Server::lanAddress();
        if (!address.empty())
            std::cout << "On this network: http://" << address << ":" << server.port << "/\n";
    }
    std::cout << "Press Ctrl+C to stop." << std::endl;
    std::signal(SIGINT, [](int) { std::_Exit(0); });
    if (browser && !SDL_OpenURL(url.c_str()))
        std::cout << "Open the address in a browser." << std::endl;
    server.serve();
}
} // namespace

int main(int argc, char** argv) {
    try {
        return run({argv + 1, argv + argc});
    } catch (const std::exception& e) {
        std::cerr << "web: " << e.what() << "\n";
        return 1;
    }
}
