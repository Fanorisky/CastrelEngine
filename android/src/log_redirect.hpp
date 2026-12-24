#pragma once
#include <android/log.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdio>
#include <iostream>
#include <string>
#include <system_error>
#include <thread>

// Sends stdout and stderr to logcat and keeps the end of stderr for error dialogs.
class LogRedirect {
  public:
    LogRedirect() {
        if (!open(streams[0], STDOUT_FILENO) || !open(streams[1], STDERR_FILENO)) {
            restore();
            closeReaders();
            return;
        }
        std::setvbuf(stdout, nullptr, _IOLBF, BUFSIZ);
        std::setvbuf(stderr, nullptr, _IOLBF, BUFSIZ);
        try {
            reader = std::thread([this] { read(); });
        } catch (const std::system_error&) {
            restore();
            closeReaders();
        }
    }
    ~LogRedirect() { stop(); }
    LogRedirect(const LogRedirect&) = delete;
    LogRedirect& operator=(const LogRedirect&) = delete;

    // Flushes everything written so far and returns the end of stderr.
    const std::string& stop() {
        if (reader.joinable()) {
            restore();
            reader.join();
            closeReaders();
        }
        return tail;
    }

  private:
    struct Stream {
        int target, priority;
        int input = -1, saved = -1;
        std::string line{};
    };
    std::array<Stream, 2> streams{Stream{STDOUT_FILENO, ANDROID_LOG_INFO},
                                  Stream{STDERR_FILENO, ANDROID_LOG_ERROR}};
    std::thread reader;
    std::string tail;

    static constexpr size_t tailSize = 4096;
    // logcat cuts longer entries.
    static constexpr size_t lineSize = 4000;

    static bool open(Stream& stream, int target) {
        int ends[2];
        if (::pipe2(ends, O_CLOEXEC) != 0) return false;
        stream.input = ends[0];
        stream.saved = ::fcntl(target, F_DUPFD_CLOEXEC, 3);
        const bool ready = stream.saved >= 0 && ::dup2(ends[1], target) >= 0;
        ::close(ends[1]);
        return ready;
    }
    // Dropping the last write end lets the reader drain the pipe and finish.
    void restore() {
        std::cout.flush();
        std::cerr.flush();
        std::fflush(stdout);
        std::fflush(stderr);
        for (auto& stream : streams) {
            if (stream.saved < 0) continue;
            ::dup2(stream.saved, stream.target);
            ::close(stream.saved);
            stream.saved = -1;
        }
    }
    void closeReaders() {
        for (auto& stream : streams) {
            if (stream.input >= 0) ::close(stream.input);
            stream.input = -1;
        }
    }
    static void write(Stream& stream) {
        if (!stream.line.empty())
            __android_log_write(stream.priority, "Castrel", stream.line.c_str());
        stream.line.clear();
    }
    void consume(Stream& stream, const char* data, size_t size) {
        for (size_t i = 0; i < size; ++i) {
            if (data[i] == '\n') {
                write(stream);
            } else {
                stream.line += data[i];
                if (stream.line.size() >= lineSize) write(stream);
            }
        }
        if (stream.target != STDERR_FILENO) return;
        tail.append(data, size);
        if (tail.size() > tailSize) tail.erase(0, tail.size() - tailSize);
    }
    void read() {
        std::array<pollfd, 2> waiting{pollfd{streams[0].input, POLLIN, 0},
                                      pollfd{streams[1].input, POLLIN, 0}};
        std::array<char, 1024> data;
        while (waiting[0].fd >= 0 || waiting[1].fd >= 0) {
            if (::poll(waiting.data(), waiting.size(), -1) < 0) {
                if (errno == EINTR) continue;
                break;
            }
            for (size_t i = 0; i < waiting.size(); ++i) {
                if (waiting[i].fd < 0 || !waiting[i].revents) continue;
                const auto size = ::read(waiting[i].fd, data.data(), data.size());
                if (size > 0) {
                    consume(streams[i], data.data(), size_t(size));
                } else if (size == 0 || errno != EINTR) {
                    write(streams[i]);
                    waiting[i].fd = -1;
                }
            }
        }
    }
};
