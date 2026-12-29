#include <arpa/inet.h>
#include <gtest/gtest.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "traffic/publisher.hpp"

namespace {

using namespace std::chrono_literals;

const traffic::Passage kCar{7, 2, 0us, 14.0F, traffic::Color::kWhite};
const std::chrono::system_clock::time_point kTime{1767032881250ms};

int listen_on(int port) {
    const int server = socket(AF_INET, SOCK_STREAM, 0);
    const int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    EXPECT_EQ(bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)), 0);
    EXPECT_EQ(listen(server, 1), 0);
    return server;
}

int port_of(int server) {
    sockaddr_in address{};
    socklen_t size = sizeof(address);
    getsockname(server, reinterpret_cast<sockaddr*>(&address), &size);
    return ntohs(address.sin_port);
}

int free_port() {
    const int server = listen_on(0);
    const int port = port_of(server);
    close(server);
    return port;
}

class FakeServer {
public:
    explicit FakeServer(int port = 0, bool confirms = true, char connect_result = 0)
        : confirms_(confirms), connect_result_(connect_result), server_(listen_on(port)) {
        thread_ = std::jthread([this](const std::stop_token& stop) { run(stop); });
    }
    ~FakeServer() {
        thread_.request_stop();
        thread_.join();
        close(server_);
    }

    [[nodiscard]] int port() const { return port_of(server_); }
    [[nodiscard]] std::vector<std::string> messages() const {
        const std::lock_guard lock(mutex_);
        return messages_;
    }

private:
    static bool has_data(int connection) {
        pollfd waiting{connection, POLLIN, 0};
        return poll(&waiting, 1, 20) > 0;
    }

    static std::string read_bytes(int connection, std::size_t size) {
        std::string bytes(size, '\0');
        return recv(connection, bytes.data(), size, MSG_WAITALL) == static_cast<ssize_t>(size)
                   ? bytes
                   : "";
    }

    void run(const std::stop_token& stop) {
        while (!stop.stop_requested()) {
            if (has_data(server_)) {
                const int client = accept(server_, nullptr, nullptr);
                while (!stop.stop_requested() && (!has_data(client) || answer(client))) {
                }
                close(client);
            }
        }
    }

    bool answer(int client) {
        const std::string header = read_bytes(client, 2);
        if (header.empty()) {
            return false;
        }
        std::size_t size = header[1] & 0x7F;
        if ((header[1] & 0x80) != 0) {
            size += static_cast<std::size_t>(read_bytes(client, 1)[0]) << 7;
        }
        const std::string body = size > 0 ? read_bytes(client, size) : "";
        const int type = static_cast<unsigned char>(header[0]) >> 4;
        std::string reply;
        if (type == 1) {
            reply = {0x20, 2, 0, connect_result_};
        } else if (type == 3) {
            const std::size_t topic = static_cast<unsigned char>(body[1]);
            const std::lock_guard lock(mutex_);
            messages_.push_back(body.substr(2, topic) + " " + body.substr(topic + 4));
            reply = confirms_ ? std::string{0x40, 2, body[topic + 2], body[topic + 3]} : "";
        }
        send(client, reply.data(), reply.size(), MSG_NOSIGNAL);
        return true;
    }

    bool confirms_;
    char connect_result_;
    int server_;
    mutable std::mutex mutex_;
    std::vector<std::string> messages_;
    std::jthread thread_;
};

bool wait_for(const std::function<bool()>& condition) {
    for (int turn = 0; turn < 500 && !condition(); ++turn) {
        std::this_thread::sleep_for(10ms);
    }
    return condition();
}

class PublisherTest : public ::testing::Test {
protected:
    void SetUp() override {
        const auto* test = ::testing::UnitTest::GetInstance()->current_test_info();
        outbox_ = std::filesystem::path(::testing::TempDir()) / "traffic_outbox" / test->name();
        std::filesystem::remove_all(outbox_);
    }

    [[nodiscard]] std::size_t saved() const {
        return static_cast<std::size_t>(
            std::distance(std::filesystem::directory_iterator(outbox_), {}));
    }

    static traffic::MqttConfig on_port(int port) { return {"127.0.0.1", port, "jetson", "secret"}; }

    std::filesystem::path outbox_;
};

TEST(ToJson, WritesWhatIsKnown) {
    EXPECT_EQ(
        traffic::to_json(kCar, "run-7", kTime),
        R"({"id":"run-7","time":1767032881250,"type":"car","color":"white","speed_mph":31.3})");
    EXPECT_EQ(traffic::to_json({8, 7, 0us, std::nullopt, std::nullopt}, "run-8", kTime),
              R"({"id":"run-8","time":1767032881250,"type":"truck"})");
}

TEST_F(PublisherTest, ForgetsAVehicleOnceItArrives) {
    const FakeServer server;
    traffic::Publisher publisher(on_port(server.port()), outbox_);
    publisher.send(kCar, kTime);

    ASSERT_TRUE(wait_for([&] { return publisher.unsent() == 0; }));
    ASSERT_EQ(server.messages().size(), 1);
    EXPECT_TRUE(server.messages()[0].starts_with(R"(traffic/vehicles {"id":")"));
    EXPECT_TRUE(server.messages()[0].ends_with(R"("speed_mph":31.3})"));
    EXPECT_EQ(saved(), 0);
}

TEST_F(PublisherTest, KeepsAVehicleUntilTheServerConfirms) {
    auto server = std::make_unique<FakeServer>(0, false);
    const int port = server->port();
    traffic::Publisher publisher(on_port(port), outbox_);
    publisher.send(kCar, kTime);
    ASSERT_TRUE(wait_for([&] { return server->messages().size() == 1; }));
    publisher.send({8, 7, 0us, std::nullopt, std::nullopt}, kTime);
    std::this_thread::sleep_for(100ms);
    EXPECT_EQ(server->messages().size(), 1);
    EXPECT_EQ(publisher.unsent(), 2);
    EXPECT_EQ(saved(), 2);

    server.reset();
    server = std::make_unique<FakeServer>(port);
    EXPECT_TRUE(wait_for([&] { return publisher.unsent() == 0; }));
    EXPECT_TRUE(server->messages().back().ends_with(R"("type":"truck"})"));
}

TEST_F(PublisherTest, SendsWhatItSavedWhenTheServerAppears) {
    const int port = free_port();
    traffic::Publisher publisher(on_port(port), outbox_);
    publisher.send(kCar, kTime);
    publisher.send({8, 7, 0us, std::nullopt, std::nullopt}, kTime);
    std::this_thread::sleep_for(100ms);
    EXPECT_EQ(publisher.unsent(), 2);

    const FakeServer server(port);
    EXPECT_TRUE(wait_for([&] { return publisher.unsent() == 0; }));
    EXPECT_EQ(server.messages().size(), 2);
    EXPECT_EQ(saved(), 0);
}

TEST_F(PublisherTest, SendsWhatAnEarlierRunLeft) {
    {
        traffic::Publisher(on_port(free_port()), outbox_).send(kCar, kTime);
    }
    ASSERT_EQ(saved(), 1);

    const FakeServer server;
    const traffic::Publisher publisher(on_port(server.port()), outbox_);
    EXPECT_TRUE(wait_for([&] { return publisher.unsent() == 0; }));
    EXPECT_EQ(server.messages().size(), 1);
}

TEST_F(PublisherTest, TellsWhenTheServerIsLostAndBack) {
    std::mutex mutex;
    std::vector<std::string> news;
    const auto heard = [&](std::size_t count) {
        return wait_for([&] {
            const std::lock_guard lock(mutex);
            return news.size() == count;
        });
    };
    auto server = std::make_unique<FakeServer>();
    const int port = server->port();
    {
        traffic::Publisher publisher(on_port(port), outbox_, [&](const std::string& text) {
            const std::lock_guard lock(mutex);
            news.push_back(text);
        });
        publisher.send(kCar, kTime);
        ASSERT_TRUE(wait_for([&] { return publisher.unsent() == 0; }));
        server.reset();
        ASSERT_TRUE(heard(1));
        server = std::make_unique<FakeServer>(port);
        ASSERT_TRUE(heard(2));
    }
    EXPECT_EQ(news, (std::vector<std::string>{"data server lost, saving vehicles",
                                              "data server connected"}));
}

TEST_F(PublisherTest, TellsOnceIfTheServerRejectsThePassword) {
    const FakeServer server(0, true, 5);
    std::mutex mutex;
    std::vector<std::string> news;
    {
        const traffic::Publisher publisher(on_port(server.port()), outbox_,
                                           [&](const std::string& text) {
                                               const std::lock_guard lock(mutex);
                                               news.push_back(text);
                                           });
        std::this_thread::sleep_for(1500ms);
    }
    ASSERT_EQ(news.size(), 1);
    EXPECT_NE(news[0].find("not authorised"), std::string::npos) << news[0];
}

}
