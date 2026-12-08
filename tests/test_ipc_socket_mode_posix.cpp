/**
 * @file test_ipc_socket_mode_posix.cpp
 * @brief The IPC socket of a POSIX or io_uring RAN is reachable by a dApp of another user.
 *
 * A real RAN E3Agent binds its IPC socket under a restrictive umask. CTest runs it again
 * over the io_uring link (link_under_test.hpp). Properties verified:
 *   (1) the socket file has mode 0666 whatever the umask of the RAN, as the ZeroMQ
 *       link's IPC sockets do, because connecting to a Unix socket needs write permission;
 *   (2) a dApp of the same user still sets up with the RAN.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "link_under_test.hpp"
#include "libe3/libe3.hpp"
#include "libe3/e3_agent.hpp"
#include "libe3/types.hpp"

#include <atomic>
#include <chrono>
#include <sstream>
#include <string>
#include <thread>

#include <sys/stat.h>
#include <unistd.h>

using namespace libe3;
using namespace std::chrono_literals;

namespace {

std::string unique_path(const char* tag) {
    static std::atomic<int> seq{0};
    std::ostringstream oss;
    oss << "/tmp/dapps/socket_mode_test_" << getpid() << "_" << seq.fetch_add(1) << "_" << tag;
    return oss.str();
}

EncodingFormat pick_encoding() {
#if defined(LIBE3_ENABLE_JSON)
    return EncodingFormat::JSON;
#else
    return EncodingFormat::ASN1;
#endif
}

E3Config make_config(E3Role role, const std::string& endpoint) {
    E3Config c;
    c.role                = role;
    c.link_layer          = libe3_test::link_for(role);
    c.transport_layer     = E3TransportLayer::IPC;
    c.setup_endpoint      = endpoint;
    c.subscriber_endpoint = endpoint + "_sub";
    c.publisher_endpoint  = endpoint + "_pub";
    c.encoding            = pick_encoding();
    c.log_level           = 0;
    c.ran_identifier      = "socket-mode-test";
    c.dapp_name           = "SocketModeDApp";
    c.dapp_version        = "1.0.0";
    c.dapp_idle_timeout_s = 0;
    c.reconnect_interval_ms = 0;
    return c;
}

}  // namespace

TEST(IpcSocketMode_posix_theSocketIsWorldWritableUnderAStrictUmask) {
    mkdir("/tmp/dapps", 0777);  // EEXIST is fine
    const std::string path = unique_path("e3");
    const std::string endpoint = "ipc://" + path;

    const mode_t before = umask(077);
    E3Agent ran(make_config(E3Role::RAN, endpoint));
    const ErrorCode started = ran.start();
    umask(before);
    ASSERT_EQ(static_cast<int>(started), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(100ms);

    // (1) Connecting to a Unix socket needs write permission on the file.
    struct stat st{};
    ASSERT_EQ(stat(path.c_str(), &st), 0);
    ASSERT_TRUE(S_ISSOCK(st.st_mode));
    ASSERT_EQ(static_cast<unsigned>(st.st_mode & 0777), 0666u);

    // (2) A dApp still sets up.
    E3Agent dapp(make_config(E3Role::DAPP, endpoint));
    ASSERT_EQ(static_cast<int>(dapp.start()), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_EQ(static_cast<int>(dapp.wait_for_setup(15000ms)), static_cast<int>(ErrorCode::SUCCESS));

    dapp.stop();
    ran.stop();
}

int main(int argc, char** argv) {
    if (const int rc = libe3_test::select_links(argc, argv); rc >= 0) return rc;
    return RUN_ALL_TESTS();
}
