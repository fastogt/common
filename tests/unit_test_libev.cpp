/*  Copyright (C) 2014-2020 FastoGT. All right reserved.

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions are
    met:

        * Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.
        * Redistributions in binary form must reproduce the above
    copyright notice, this list of conditions and the following disclaimer
    in the documentation and/or other materials provided with the
    distribution.
        * Neither the name of FastoGT. nor the names of its
    contributors may be used to endorse or promote products derived from
    this software without specific prior written permission.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
    "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
    LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
    A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
    OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
    SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
    LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
    DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
    THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
    (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
    OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include <common/libev/http/http_client.h>
#include <common/uri/gurl.h>

#include <common/libev/async_io_client.h>
#include <common/libev/io_loop_observer.h>
#include <common/libev/tcp/tcp_client.h>
#include <common/libev/tcp/tcp_server.h>

#include <common/threads/thread_manager.h>

#include <common/net/net.h>

#if defined(HAVE_OPENSSL)
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>

#include <atomic>
#include <cstdio>

#include <common/net/socket_tcp_tls.h>
#endif

namespace {
const common::net::HostAndPort g_hs("localhost", 8013);
}

class ServerHandler : public common::libev::IoLoopObserver {
 public:
  ServerHandler() {}

  ~ServerHandler() {}

  void PreLooped(common::libev::IoLoop* server) override {}

  void Accepted(common::libev::IoClient* client) override {
    common::libev::tcp::TcpServer* sserver = static_cast<common::libev::tcp::TcpServer*>(client->GetServer());
    std::vector<common::libev::IoClient*> cl = sserver->GetClients();
  }

  void Moved(common::libev::IoLoop* server, common::libev::IoClient* client) override {
    UNUSED(server);
    UNUSED(client);
  }

  void Closed(common::libev::IoClient* client) override {
    common::libev::tcp::TcpServer* sserver = static_cast<common::libev::tcp::TcpServer*>(client->GetServer());
    std::vector<common::libev::IoClient*> cl = sserver->GetClients();
  }

  void TimerEmited(common::libev::IoLoop* server, common::libev::timer_id_t id) override {
    UNUSED(server);
    UNUSED(id);
  }

  void Accepted(common::libev::IoChild* child) override { UNUSED(child); }
  void Moved(common::libev::IoLoop* server, common::libev::IoChild* child) override {
    UNUSED(server);
    UNUSED(child);
  }

  void ChildStatusChanged(common::libev::IoChild* child, int status, int signal) override {
    UNUSED(child);
    UNUSED(status);
    UNUSED(signal);
  }

  void DataReceived(common::libev::IoClient* client) override { UNUSED(client); }

  void DataReadyToWrite(common::libev::IoClient* client) override { UNUSED(client); }

  void Accepted(common::libev::AsyncIoClient* client) override { UNUSED(client); }
  void Moved(common::libev::IoLoop* server, common::libev::AsyncIoClient* client) override {
    UNUSED(server);
    UNUSED(client);
  }
  void Closed(common::libev::AsyncIoClient* client) override { UNUSED(client); }

  void AsyncDataWriteCompleted(common::libev::AsyncIoClient* client, size_t bytes_written) override {
    UNUSED(client);
    UNUSED(bytes_written);
  }
  void AsyncDataReadCompleted(common::libev::AsyncIoClient* client, size_t bytes_read) override {
    UNUSED(client);
    UNUSED(bytes_read);
  }

  void PostLooped(common::libev::IoLoop* server) override {
    std::vector<common::libev::IoClient*> cl = server->GetClients();
    ASSERT_TRUE(cl.empty());
  }
};

void ExitServer(common::libev::tcp::TcpServer* ser) {
  common::threads::PlatformThread::Sleep(1000);
  timeval tv = {1, 0};
  common::net::socket_info sc;
  ASSERT_EQ(g_hs, ser->GetHost());
  common::ErrnoError err = common::net::connect(g_hs, common::net::ST_SOCK_STREAM, &tv, &sc);
  ASSERT_FALSE(err);
  common::threads::PlatformThread::Sleep(1000);
  ser->Stop();
}

TEST(Libev, IoServer) {
  ServerHandler hand;
  auto sock = new common::net::ServerSocketEvTcp(g_hs);
  common::libev::tcp::TcpServer* serv = new common::libev::tcp::TcpServer(sock, false, &hand);
  common::ErrnoError err = serv->Bind(true);
  ASSERT_FALSE(err);

  err = serv->Listen(5);
  ASSERT_FALSE(err);

  auto tp = THREAD_MANAGER()->CreateThread(&ExitServer, serv);
  GTEST_ASSERT_EQ(tp->GetHandle(), common::threads::invalid_thread_handle());
  bool res_start = tp->Start();
  ASSERT_TRUE(res_start);

  int res_exec = serv->Exec();
  ASSERT_TRUE(res_exec == EXIT_SUCCESS);
  tp->Join();
  delete serv;
}

//

#define BUF_SIZE 4096
#define HOST "example.com"
namespace {
const common::uri::GURL http_url("http://" HOST);
const common::net::HostAndPort kHostAndPort(HOST, 80);
const common::libev::http::HttpServerInfo kHinf(PROJECT_NAME_TITLE, PROJECT_DOMAIN);
}  // namespace

class ServerWebHandler : public common::libev::IoLoopObserver {
  const common::libev::http::HttpServerInfo info_;

 public:
  explicit ServerWebHandler(const common::libev::http::HttpServerInfo& info) : info_(info) {}

  ~ServerWebHandler() {}

  const common::libev::http::HttpServerInfo& info() const { return info_; }

  void PreLooped(common::libev::IoLoop* server) override {
    common::libev::tcp::TcpServer* sserver = static_cast<common::libev::tcp::TcpServer*>(server);
    common::net::socket_info sc;
    common::ErrnoError errn = common::net::connect(kHostAndPort, common::net::ST_SOCK_STREAM, nullptr, &sc);
    ASSERT_FALSE(errn);

    common::libev::http::HttpServerClient* cl = new common::libev::http::HttpServerClient(sserver, sc);
    ignore_result(cl->SetBlocking(false));
    ignore_result(sserver->RegisterClient(cl));
    errn = cl->Get(http_url, true);
    ASSERT_FALSE(errn);
  }

  void Accepted(common::libev::IoClient* client) override {
    common::libev::tcp::TcpServer* sserver = static_cast<common::libev::tcp::TcpServer*>(client->GetServer());
    std::vector<common::libev::IoClient*> cl = sserver->GetClients();
    ASSERT_TRUE(cl.empty());
  }

  void Moved(common::libev::IoLoop* server, common::libev::IoClient* client) override {
    UNUSED(server);
    UNUSED(client);
  }

  void Closed(common::libev::IoClient* client) override {
    common::libev::tcp::TcpServer* sserver = static_cast<common::libev::tcp::TcpServer*>(client->GetServer());
    std::vector<common::libev::IoClient*> cl = sserver->GetClients();
    ASSERT_EQ(cl.size(), 1);
  }

  void TimerEmited(common::libev::IoLoop* server, common::libev::timer_id_t id) override {
    UNUSED(server);
    UNUSED(id);
  }

  void Accepted(common::libev::IoChild* child) override { UNUSED(child); }
  void Moved(common::libev::IoLoop* server, common::libev::IoChild* child) override {
    UNUSED(server);
    UNUSED(child);
  }

  void ChildStatusChanged(common::libev::IoChild* child, int status, int signal) override {
    UNUSED(child);
    UNUSED(status);
    UNUSED(signal);
  }

  void DataReceived(common::libev::IoClient* client) override {
    char buff[BUF_SIZE] = {0};
    size_t nread = 0;
    common::ErrnoError errn = client->Read(buff, BUF_SIZE, &nread);
    if ((errn && errn->GetErrorCode() != EAGAIN) || nread == 0) {
      ignore_result(client->Close());
      delete client;
      return;
    }

    common::libev::http::HttpServerClient* hclient = dynamic_cast<common::libev::http::HttpServerClient*>(client);
    CHECK(hclient);
    common::http::HttpResponse resp;
    size_t not_parsed;
    common::Error err = common::http::parse_http_response(std::string(buff, nread), &resp, &not_parsed);
    ASSERT_FALSE(err);
  }

  void DataReadyToWrite(common::libev::IoClient* client) override { UNUSED(client); }

  void Accepted(common::libev::AsyncIoClient* client) override { UNUSED(client); }
  void Moved(common::libev::IoLoop* server, common::libev::AsyncIoClient* client) override {
    UNUSED(server);
    UNUSED(client);
  }
  void Closed(common::libev::AsyncIoClient* client) override { UNUSED(client); }

  void AsyncDataWriteCompleted(common::libev::AsyncIoClient* client, size_t bytes_written) override {
    UNUSED(client);
    UNUSED(bytes_written);
  }
  void AsyncDataReadCompleted(common::libev::AsyncIoClient* client, size_t bytes_read) override {
    UNUSED(client);
    UNUSED(bytes_read);
  }

  void PostLooped(common::libev::IoLoop* server) override {
    std::vector<common::libev::IoClient*> cl = server->GetClients();
    ASSERT_TRUE(cl.empty());
  }
};

void ExitHttpServer(common::libev::tcp::TcpServer* ser) {
  common::threads::PlatformThread::Sleep(1000);
  ser->Stop();
}

TEST(Libev, Http) {
  ServerWebHandler hand(kHinf);
  auto sock = new common::net::ServerSocketEvTcp(g_hs);
  common::libev::tcp::TcpServer* serv = new common::libev::tcp::TcpServer(sock, false, &hand);
  common::ErrnoError err = serv->Bind(true);
  ASSERT_FALSE(err);

  err = serv->Listen(5);
  ASSERT_FALSE(err);

  auto tp = THREAD_MANAGER()->CreateThread(&ExitHttpServer, serv);
  GTEST_ASSERT_EQ(tp->GetHandle(), common::threads::invalid_thread_handle());
  bool res_start = tp->Start();
  ASSERT_TRUE(res_start);

  int res_exec = serv->Exec();
  ASSERT_TRUE(res_exec == EXIT_SUCCESS);
  tp->Join();
  delete serv;
}

#if defined(HAVE_OPENSSL)
namespace {
const common::net::HostAndPort kTlsHost("127.0.0.1", 8014);
const char kPing[] = "ping";
const int kClientTimeoutSec = 3;

class TlsEchoClient : public common::libev::tcp::TcpClient {
 public:
  TlsEchoClient(common::libev::IoLoop* server, const common::net::socket_info& info, SSL* ssl)
      : TcpClient(server, new common::net::TcpTlsSocketHolder(info, ssl)) {}
};

class TlsEchoServer : public common::libev::tcp::TcpServer {
 public:
  TlsEchoServer(common::net::IServerSocketEv* sock, common::libev::IoLoopObserver* observer)
      : TcpServer(sock, false, observer) {}

  common::libev::tcp::TcpClient* CreateClient(const common::net::socket_info& info, void* user) override {
    return new TlsEchoClient(this, info, static_cast<SSL*>(user));
  }
};

class TlsEchoHandler : public ServerHandler {
 public:
  std::atomic<int> closed{0};

  void Closed(common::libev::IoClient* client) override {
    UNUSED(client);
    closed++;
  }

  void DataReceived(common::libev::IoClient* client) override {
    char buf[64];
    size_t n = 0;
    common::ErrnoError err = client->SingleRead(buf, sizeof(buf), &n);
    if (!err) {
      size_t written = 0;
      err = client->Write(buf, n, &written);
    }
    if (err) {
      ignore_result(client->Close());
      delete client;
    }
  }
};

void WriteSelfSigned(const std::string& cert_path, const std::string& key_path) {
  EVP_PKEY* pkey = nullptr;
  EVP_PKEY_CTX* kctx = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr);
  ASSERT_EQ(1, EVP_PKEY_keygen_init(kctx));
  ASSERT_EQ(1, EVP_PKEY_CTX_set_rsa_keygen_bits(kctx, 2048));
  ASSERT_EQ(1, EVP_PKEY_keygen(kctx, &pkey));
  EVP_PKEY_CTX_free(kctx);

  X509* x = X509_new();
  ASN1_INTEGER_set(X509_get_serialNumber(x), 1);
  X509_gmtime_adj(X509_getm_notBefore(x), 0);
  X509_gmtime_adj(X509_getm_notAfter(x), 3600);
  X509_set_pubkey(x, pkey);
  ASSERT_NE(0, X509_sign(x, pkey, EVP_sha256()));

  FILE* f = fopen(cert_path.c_str(), "w");
  ASSERT_TRUE(f);
  ASSERT_EQ(1, PEM_write_X509(f, x));
  fclose(f);
  f = fopen(key_path.c_str(), "w");
  ASSERT_TRUE(f);
  ASSERT_EQ(1, PEM_write_PrivateKey(f, pkey, nullptr, nullptr, 0, nullptr, nullptr));
  fclose(f);
  X509_free(x);
  EVP_PKEY_free(pkey);
}

int ConnectTcp() {
  common::net::socket_info sc;
  timeval tv = {kClientTimeoutSec, 0};
  common::ErrnoError err = common::net::connect(kTlsHost, common::net::ST_SOCK_STREAM, &tv, &sc);
  if (err) {
    return -1;
  }
  setsockopt(sc.fd(), SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  return sc.fd();
}

SSL* ConnectTls(SSL_CTX* ctx, int fd) {
  SSL* ssl = SSL_new(ctx);
  SSL_set_fd(ssl, fd);
  if (SSL_connect(ssl) != 1) {
    SSL_free(ssl);
    return nullptr;
  }
  return ssl;
}

bool PingPong(SSL* ssl) {
  char buf[sizeof(kPing)] = {0};
  return ssl && SSL_write(ssl, kPing, sizeof(kPing)) == sizeof(kPing) &&
         SSL_read(ssl, buf, sizeof(buf)) == sizeof(buf) && memcmp(buf, kPing, sizeof(buf)) == 0;
}

void TlsClients(common::libev::tcp::TcpServer* serv, TlsEchoHandler* hand, int max_version) {
  SSL_CTX* ctx = SSL_CTX_new(TLS_client_method());
  SSL_CTX_set_max_proto_version(ctx, max_version);

  const int silent = ConnectTcp();
  EXPECT_GE(silent, 0);

  const int partial = ConnectTcp();
  EXPECT_EQ(3, send(partial, "\x16\x03\x01", 3, 0));

  const int garbage = ConnectTcp();
  EXPECT_EQ(18, send(garbage, "GET / HTTP/1.0\r\n\r\n", 18, 0));

  // browsers preconnect: the handshake is done, the request comes later
  const int preconnected = ConnectTcp();
  SSL* preconnected_ssl = ConnectTls(ctx, preconnected);
  EXPECT_TRUE(preconnected_ssl);

  const int good = ConnectTcp();
  SSL* good_ssl = ConnectTls(ctx, good);
  EXPECT_TRUE(PingPong(good_ssl));
  EXPECT_TRUE(PingPong(preconnected_ssl));
  EXPECT_TRUE(PingPong(good_ssl));

  SSL_free(good_ssl);
  SSL_free(preconnected_ssl);
  for (int fd : {silent, partial, garbage, preconnected, good}) {
    close(fd);
  }
  SSL_CTX_free(ctx);

  for (int i = 0; i < 300 && hand->closed < 5; ++i) {
    common::threads::PlatformThread::Sleep(10);
  }
  EXPECT_EQ(5, hand->closed);
  serv->Stop();
}

void RunTlsServer(int max_version) {
  const std::string cert = "/tmp/common_tls_test.crt";
  const std::string key = "/tmp/common_tls_test.key";
  WriteSelfSigned(cert, key);

  TlsEchoHandler hand;
  auto sock = new common::net::ServerSocketEvTcpTls(kTlsHost);
  common::ErrnoError err = sock->LoadCertificates(cert, key);
  ASSERT_FALSE(err);
  std::unique_ptr<TlsEchoServer> serv(new TlsEchoServer(sock, &hand));
  err = serv->Bind(true);
  ASSERT_FALSE(err);
  err = serv->Listen(5);
  ASSERT_FALSE(err);

  common::libev::tcp::TcpServer* base = serv.get();
  auto tp = THREAD_MANAGER()->CreateThread(&TlsClients, base, &hand, max_version);
  ASSERT_TRUE(tp->Start());
  EXPECT_EQ(EXIT_SUCCESS, serv->Exec());
  tp->Join();
  unlink(cert.c_str());
  unlink(key.c_str());
}
}  // namespace

TEST(Libev, StalledTlsClientDoesNotBlockOthersTls13) {
  RunTlsServer(TLS1_3_VERSION);
}

TEST(Libev, StalledTlsClientDoesNotBlockOthersTls12) {
  RunTlsServer(TLS1_2_VERSION);
}
#endif
