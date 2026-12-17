#include <algorithm>
#include <arpa/inet.h>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <mutex>
#include <sys/socket.h>
#include <netinet/tcp.h>
#include <unistd.h>

using namespace std;
using Clock = chrono::steady_clock;

int PORT = 1234;
int REQUESTS = 100000;
int CLIENTS = 10;
int PIPELINE = 1;
int VALUE_SIZE = 64;

mutex result_mutex;
vector<double> latencies;
vector<string> errors;

void append_u32(string &buf, uint32_t n) {
    buf.append(reinterpret_cast<const char *>(&n), 4);
}

string encode(const vector<string> &args) {
    string payload;
    append_u32(payload, args.size());

    for (const auto &arg : args) {
        append_u32(payload, arg.size());
        payload += arg;
    }

    string request;
    append_u32(request, payload.size());
    request += payload;
    return request;
}

void write_all(int fd, const string &data) {
    size_t sent = 0;

    while (sent < data.size()) {
        ssize_t n = send(
            fd, data.data() + sent,
            data.size() - sent, MSG_NOSIGNAL
        );

        if (n <= 0)
            throw runtime_error("send failed");

        sent += n;
    }
}

void read_exact(int fd, char *buf, size_t size) {
    size_t received = 0;

    while (received < size) {
        ssize_t n = recv(
            fd, buf + received,
            size - received, 0
        );

        if (n <= 0)
            throw runtime_error("recv failed");

        received += n;
    }
}

string read_response(int fd) {
    uint32_t length;
    read_exact(fd, reinterpret_cast<char *>(&length), 4);

    if (length == 0 || length > 1024 * 1024)
        throw runtime_error("Invalid response length");

    string response(length, '\0');
    read_exact(fd, response.data(), length);

    if (response[0] == 1)
        throw runtime_error("Server returned an error");

    return response;
}

int connect_server() {
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd < 0)
        throw runtime_error("socket failed");

    int yes = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY,
               &yes, sizeof(yes));

    timeval timeout{10, 0};

    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO,
               &timeout, sizeof(timeout));

    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO,
               &timeout, sizeof(timeout));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (connect(fd, (sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        throw runtime_error("connect failed");
    }

    return fd;
}

void worker(int id, int count, bool is_set) {
    int fd = -1;
    vector<double> local;
    local.reserve(count);

    try {
        fd = connect_server();

        string value(VALUE_SIZE, 'x');

        string expected(1, '\x02');
        append_u32(expected, value.size());
        expected += value;

        for (int i = 0; i < count; i += PIPELINE) {
            int batch = min(PIPELINE, count - i);
            string requests;

            for (int j = 0; j < batch; j++) {
                string key = "bench:" + to_string(id)
                           + ":" + to_string(i + j);

                if (is_set)
                    requests += encode({"set", key, value});
                else
                    requests += encode({"get", key});
            }

            auto start = Clock::now();

            write_all(fd, requests);

            for (int j = 0; j < batch; j++) {
                string response = read_response(fd);

                if (!is_set && response != expected)
                    throw runtime_error("GET validation failed");

                if (is_set && response != string(1, '\0'))
                    throw runtime_error("SET validation failed");

                auto end = Clock::now();

                double ms =
                    chrono::duration<double, milli>(
                        end - start
                    ).count();

                local.push_back(ms);
            }
        }

    } catch (const exception &e) {
        lock_guard<mutex> lock(result_mutex);
        errors.push_back(e.what());
    }

    if (fd >= 0)
        close(fd);

    lock_guard<mutex> lock(result_mutex);

    latencies.insert(
        latencies.end(),
        local.begin(),
        local.end()
    );
}

bool benchmark(bool is_set) {
    latencies.clear();
    errors.clear();

    vector<thread> threads;
    auto start = Clock::now();

    for (int i = 0; i < CLIENTS; i++) {
        int count = REQUESTS / CLIENTS
                  + (i < REQUESTS % CLIENTS);

        threads.emplace_back(worker, i, count, is_set);
    }

    for (auto &t : threads)
        t.join();

    double elapsed =
        chrono::duration<double>(
            Clock::now() - start
        ).count();

    if (!errors.empty() || latencies.size() != REQUESTS) {
        cerr << "Benchmark failed\n";

        for (const auto &err : errors)
            cerr << err << '\n';

        return false;
    }

    sort(latencies.begin(), latencies.end());

    auto percentile = [](double p) {
        size_t index = ceil(p * latencies.size()) - 1;
        return latencies[index];
    };

    double average =
        accumulate(latencies.begin(), latencies.end(), 0.0)
        / latencies.size();

    cout << "\n--- "
         << (is_set ? "SET" : "GET")
         << " BENCHMARK ---\n";

    cout << "Clients:    " << CLIENTS << '\n';
    cout << "Requests:   " << latencies.size() << '\n';
    cout << "Pipeline:   " << PIPELINE << '\n';
    cout << "Value size: " << VALUE_SIZE << " bytes\n";
    cout << "Duration:   " << elapsed << " sec\n";
    cout << "Throughput: " << latencies.size() / elapsed
         << " req/sec\n";
    cout << "Average:    " << average << " ms\n";
    cout << "P50:        " << percentile(0.50) << " ms\n";
    cout << "P95:        " << percentile(0.95) << " ms\n";
    cout << "P99:        " << percentile(0.99) << " ms\n";
    cout << "Max:        " << latencies.back() << " ms\n";

    return true;
}

int main(int argc, char **argv) {
    if (argc > 1) REQUESTS = stoi(argv[1]);
    if (argc > 2) CLIENTS = stoi(argv[2]);
    if (argc > 3) PIPELINE = stoi(argv[3]);
    if (argc > 4) VALUE_SIZE = stoi(argv[4]);

    if (REQUESTS <= 0 || CLIENTS <= 0 ||
        PIPELINE <= 0 || VALUE_SIZE <= 0 ||
        CLIENTS > REQUESTS || PIPELINE > 64 ||
        VALUE_SIZE > 3000) {
        cerr << "Invalid benchmark parameters\n";
        return 1;
    }

    if (!benchmark(true))
        return 1;

    if (!benchmark(false))
        return 1;
}