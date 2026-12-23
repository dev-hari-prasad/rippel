// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/ai_settings/ripple_ai_settings_handler.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>

#include <utility>

#include "base/command_line.h"
#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_file.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "base/process/launch.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/threading/platform_thread.h"
#include "base/threading/scoped_blocking_call.h"
#include "base/time/time.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_ui.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"

namespace ripple {

namespace {

constexpr char kServiceBinaryName[] = "ripple-orchestrator";
constexpr size_t kMaxConnectionFileBytes = 4096;
constexpr size_t kMaxResponseBytes = 2 * 1024 * 1024;
constexpr base::TimeDelta kStartTimeout = base::Seconds(10);
constexpr base::TimeDelta kPollInterval = base::Milliseconds(100);

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("ripple_ai_settings", R"(
        semantics {
          sender: "Ripple AI settings"
          description:
            "Reads and saves AI provider and agent settings through Ripple's "
            "agent service, which runs on this computer."
          trigger: "User opens or changes ripple://settings/ai."
          data: "Provider settings and, when the user enters one, an API key."
          destination: LOCAL
        }
        policy {
          cookies_allowed: NO
          setting: "Not applicable; only reaches 127.0.0.1."
          policy_exception_justification: "Loopback only."
        })");

base::FilePath RippleHome() {
  std::unique_ptr<base::Environment> env = base::Environment::Create();
  std::optional<std::string> home = env->GetVar("RIPPLE_HOME");
  if (home && !home->empty()) {
    return base::FilePath(*home);
  }
  return base::GetHomeDir().AppendASCII(".ripple");
}

// Pid of the service this browser launched, touched only on the service
// sequence. Reaped with WNOHANG so an exited service never lingers as a
// zombie that kill(pid, 0) would still report as alive.
int g_launched_pid = 0;

void ReapLaunchedService() {
  if (g_launched_pid > 0 &&
      HANDLE_EINTR(waitpid(g_launched_pid, nullptr, WNOHANG)) ==
          g_launched_pid) {
    g_launched_pid = 0;
  }
}

bool IsProcessAlive(int pid) {
  ReapLaunchedService();
  return pid > 0 && kill(pid, 0) == 0;
}

// {url, token, pid} from orchestrator.json, if it describes a live service
// on loopback.
std::optional<base::DictValue> ReadConnection(const base::FilePath& home) {
  std::string contents;
  if (!base::ReadFileToStringWithMaxSize(home.AppendASCII("orchestrator.json"),
                                         &contents, kMaxConnectionFileBytes)) {
    return std::nullopt;
  }
  std::optional<base::DictValue> parsed =
      base::JSONReader::ReadDict(contents, base::JSON_PARSE_RFC);
  if (!parsed) {
    return std::nullopt;
  }
  const std::string* url = parsed->FindString("url");
  const std::string* token = parsed->FindString("token");
  std::optional<int> pid = parsed->FindInt("pid");
  if (!url || !token || token->empty() || !pid || !IsProcessAlive(*pid) ||
      !(base::StartsWith(*url, "http://127.0.0.1:") ||
        base::StartsWith(*url, "http://localhost:"))) {
    return std::nullopt;
  }
  base::DictValue result;
  result.Set("url", *url);
  result.Set("token", *token);
  result.Set("pid", *pid);
  return result;
}

base::FilePath ServiceBinary() {
  std::unique_ptr<base::Environment> env = base::Environment::Create();
  std::optional<std::string> override_path =
      env->GetVar("RIPPLE_ORCHESTRATOR_BIN");
  if (override_path && !override_path->empty()) {
    return base::FilePath(*override_path);
  }
  base::FilePath exe_dir;
  if (!base::PathService::Get(base::DIR_EXE, &exe_dir)) {
    return base::FilePath();
  }
  return exe_dir.AppendASCII(kServiceBinaryName);
}

// Launches the bundled service and waits for its connection file. Returns
// nullopt if it exits early (for example, the port is taken).
std::optional<base::DictValue> LaunchService(const base::FilePath& home,
                                             const base::FilePath& binary,
                                             bool ephemeral_port) {
  base::CommandLine command(binary);
  command.AppendSwitch("embedded");
  command.AppendSwitchPath("home", home);
  if (ephemeral_port) {
    command.AppendSwitchASCII("port", "0");
  }

  base::LaunchOptions options;
  base::ScopedFD log(HANDLE_EINTR(
      open(home.AppendASCII("orchestrator.log").value().c_str(),
           O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600)));
  if (log.is_valid()) {
    options.fds_to_remap.emplace_back(log.get(), STDOUT_FILENO);
    options.fds_to_remap.emplace_back(log.get(), STDERR_FILENO);
  }
  base::Process process = base::LaunchProcess(command, options);
  if (!process.IsValid()) {
    return std::nullopt;
  }
  const int pid = process.Pid();
  g_launched_pid = pid;

  const base::TimeTicks deadline = base::TimeTicks::Now() + kStartTimeout;
  while (base::TimeTicks::Now() < deadline) {
    std::optional<base::DictValue> connection = ReadConnection(home);
    if (connection && connection->FindInt("pid") == pid) {
      return connection;
    }
    if (!IsProcessAlive(pid)) {
      return std::nullopt;
    }
    base::PlatformThread::Sleep(kPollInterval);
  }
  return std::nullopt;
}

// Runs on the service sequence, so concurrent requests never start two
// services.
std::optional<base::DictValue> EnsureServiceRunning() {
  base::ScopedBlockingCall blocking(FROM_HERE, base::BlockingType::MAY_BLOCK);
  const base::FilePath home = RippleHome();
  if (std::optional<base::DictValue> running = ReadConnection(home)) {
    return running;
  }
  const base::FilePath binary = ServiceBinary();
  if (binary.empty() || !base::PathExists(binary)) {
    LOG(ERROR) << "Ripple agent service binary not found at " << binary;
    return std::nullopt;
  }
  if (!base::CreateDirectory(home)) {
    return std::nullopt;
  }
  base::SetPosixFilePermissions(home, 0700);
  if (std::optional<base::DictValue> started =
          LaunchService(home, binary, /*ephemeral_port=*/false)) {
    return started;
  }
  // The default port may be taken by something else; any free port works
  // because the browser reads the address from the connection file.
  return LaunchService(home, binary, /*ephemeral_port=*/true);
}

scoped_refptr<base::SequencedTaskRunner> ServiceTaskRunner() {
  static base::NoDestructor<scoped_refptr<base::SequencedTaskRunner>> runner(
      base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
           base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN}));
  return *runner;
}

bool IsAllowedRequest(const std::string& method, const std::string& path) {
  const bool method_ok = method == "GET" || method == "POST" ||
                         method == "PATCH" || method == "DELETE";
  const bool path_ok =
      (base::StartsWith(path, "/agent/") || path == "/providers/auth") &&
      path.find("..") == std::string::npos;
  return method_ok && path_ok;
}

}  // namespace

RippleAiSettingsHandler::RippleAiSettingsHandler() = default;
RippleAiSettingsHandler::~RippleAiSettingsHandler() = default;

void RippleAiSettingsHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "rippleAgentRequest",
      base::BindRepeating(&RippleAiSettingsHandler::HandleAgentRequest,
                          base::Unretained(this)));
}

void RippleAiSettingsHandler::OnJavascriptDisallowed() {
  weak_factory_.InvalidateWeakPtrs();
}

void RippleAiSettingsHandler::HandleAgentRequest(const base::ListValue& args) {
  AllowJavascript();
  CHECK_EQ(args.size(), 4u);
  PendingRequest request{args[0].GetString(), args[1].GetString(),
                         args[2].GetString(), args[3].GetString()};
  if (!IsAllowedRequest(request.method, request.path)) {
    Reply(request.callback_id, 400, R"({"error":"request not allowed"})");
    return;
  }
  ServiceTaskRunner()->PostTaskAndReplyWithResult(
      FROM_HERE, base::BindOnce(&EnsureServiceRunning),
      base::BindOnce(&RippleAiSettingsHandler::OnServiceReady,
                     weak_factory_.GetWeakPtr(), std::move(request)));
}

void RippleAiSettingsHandler::OnServiceReady(
    PendingRequest request,
    std::optional<base::DictValue> connection) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  if (!connection) {
    Reply(request.callback_id, 0,
          R"({"error":"Ripple's agent service could not be started"})");
    return;
  }
  auto resource = std::make_unique<network::ResourceRequest>();
  resource->url = GURL(*connection->FindString("url") + request.path);
  resource->method = request.method;
  resource->credentials_mode = network::mojom::CredentialsMode::kOmit;
  resource->headers.SetHeader(net::HttpRequestHeaders::kAuthorization,
                              "Bearer " + *connection->FindString("token"));
  std::unique_ptr<network::SimpleURLLoader> loader =
      network::SimpleURLLoader::Create(std::move(resource),
                                       kTrafficAnnotation);
  loader->SetAllowHttpErrorResults(true);
  if (!request.body.empty()) {
    loader->AttachStringForUpload(std::move(request.body),
                                  "application/json");
  }
  network::SimpleURLLoader* raw = loader.get();
  raw->DownloadToString(
      Profile::FromWebUI(web_ui())
          ->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(&RippleAiSettingsHandler::OnResponse,
                     weak_factory_.GetWeakPtr(),
                     std::move(request.callback_id), std::move(loader)),
      kMaxResponseBytes);
}

void RippleAiSettingsHandler::OnResponse(
    std::string callback_id,
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> body) {
  int status = 0;
  if (loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    status = loader->ResponseInfo()->headers->response_code();
  }
  if (!body) {
    Reply(callback_id, status,
          R"({"error":"No response from Ripple's agent service"})");
    return;
  }
  Reply(callback_id, status, *body);
}

void RippleAiSettingsHandler::Reply(const std::string& callback_id,
                                    int status,
                                    const std::string& body) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  base::DictValue result;
  result.Set("status", status);
  result.Set("body", body);
  ResolveJavascriptCallback(base::Value(callback_id),
                            base::Value(std::move(result)));
}

}  // namespace ripple
