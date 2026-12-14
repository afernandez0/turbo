#include <turbo/lsp/client.h>
#include <turbo/lsp/jsonrpc.h>
#include <turbo/lsp/process.h>

#include <chrono>
#include <unistd.h>

namespace turbo {
namespace lsp {

Client::Client(Options options) noexcept :
    opts(std::move(options))
{
}

std::unique_ptr<Client> Client::start(Options options, std::string &error)
{
    std::unique_ptr<Client> client {new Client(std::move(options))};
    client->process = Process::spawn(client->opts.command, client->opts.rootPath, error);
    if (!client->process)
        return nullptr;
    client->stdoutThread = std::thread([c = client.get()] { c->readStdout(); });
    client->stderrThread = std::thread([c = client.get()] { c->readStderr(); });
    client->sendInitialize();
    return client;
}

Client::~Client()
{
    if (process)
    {
        process->closeStdin();
        process->terminate(200);
    }
    joinThreads();
}

void Client::joinThreads() noexcept
{
    if (process)
        process->cancelReads();
    if (stdoutThread.joinable())
        stdoutThread.join();
    if (stderrThread.joinable())
        stderrThread.join();
}

/////////////////////////////////////////////////////////////////////////
// Background threads

void Client::pushIncoming(std::string msg, bool isLog)
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        (isLog ? logLines : incoming).push_back(std::move(msg));
    }
    if (opts.wakeUp)
        opts.wakeUp();
}

void Client::readStdout()
{
    MessageReader reader;
    char buf[16*1024];
    ssize_t n;
    while ((n = process->readStdout(buf, sizeof(buf))) > 0)
    {
        bool ok = reader.feed({buf, (size_t) n}, [&] (std::string body) {
            pushIncoming(std::move(body), false);
        });
        if (!ok)
        {
            pushIncoming("malformed message header; closing the connection", true);
            break;
        }
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        readerFinished = true;
    }
    if (opts.wakeUp)
        opts.wakeUp();
}

void Client::readStderr()
{
    std::string line;
    char buf[4096];
    ssize_t n;
    while ((n = process->readStderr(buf, sizeof(buf))) > 0)
    {
        for (ssize_t i = 0; i < n; ++i)
        {
            if (buf[i] == '\n')
            {
                pushIncoming(std::move(line), true);
                line.clear();
            }
            else if (buf[i] != '\r' && line.size() < 4096)
                line.push_back(buf[i]);
        }
    }
    if (!line.empty())
        pushIncoming(std::move(line), true);
}

/////////////////////////////////////////////////////////////////////////
// Outgoing messages

void Client::send(const json &msg, bool bypassQueue)
{
    if (currentState == State::Exited)
        return;
    std::string body = msg.dump(-1, ' ', false, json::error_handler_t::replace);
    if (currentState == State::Initializing && !bypassQueue)
        queuedOutgoing.push_back(std::move(body));
    else if (!process->write(frameMessage(body)))
        log("failed to write to the server");
}

void Client::request(const std::string &method, json params, ResponseHandler handler)
{
    long id = nextId++;
    if (handler)
        pending[id] = std::move(handler);
    json msg = {{"jsonrpc", "2.0"}, {"id", id}, {"method", method}};
    if (!params.is_null()) // JSON-RPC forbids 'params: null'.
        msg["params"] = std::move(params);
    send(msg);
}

void Client::notify(const std::string &method, json params)
{
    json msg = {{"jsonrpc", "2.0"}, {"method", method}};
    if (!params.is_null())
        msg["params"] = std::move(params);
    send(msg);
}

void Client::sendInitialize()
{
    std::string rootUri = pathToUri(opts.rootPath);
    std::string folderName = opts.rootPath;
    if (auto slash = folderName.find_last_of('/'); slash != std::string::npos && slash + 1 < folderName.size())
        folderName = folderName.substr(slash + 1);
    json params = {
        {"processId", (int) getpid()},
        {"clientInfo", {{"name", "turbo"}}},
        {"rootPath", opts.rootPath},
        {"rootUri", rootUri},
        {"workspaceFolders", json::array({{{"uri", rootUri}, {"name", folderName}}})},
        {"capabilities", {
            {"general", {
                {"positionEncodings", {"utf-8", "utf-16"}},
            }},
            {"textDocument", {
                {"synchronization", {
                    {"dynamicRegistration", false},
                    {"didSave", true},
                    {"willSave", false},
                    {"willSaveWaitUntil", false},
                }},
                {"publishDiagnostics", {
                    {"relatedInformation", false},
                    {"versionSupport", true},
                }},
                // 'parseLocations' and 'parseSymbols' understand all the result kinds.
                {"definition", {{"linkSupport", true}}},
                {"declaration", {{"linkSupport", true}}},
                {"typeDefinition", {{"linkSupport", true}}},
                {"references", json::object()},
                {"documentSymbol", {{"hierarchicalDocumentSymbolSupport", true}}},
                {"formatting", json::object()},
                {"documentLink", json::object()},
                {"rangeFormatting", json::object()},
                {"rename", {{"prepareSupport", true}}},
                {"codeAction", {
                    {"codeActionLiteralSupport", {{"codeActionKind", {{"valueSet", {
                        "", "quickfix", "refactor", "refactor.extract", "refactor.inline",
                        "refactor.rewrite", "source", "source.organizeImports", "source.fixAll",
                    }}}}}},
                    {"isPreferredSupport", true},
                    {"dataSupport", true},
                    {"resolveSupport", {{"properties", {"edit"}}}},
                }},
                // See 'markdownToPlain' and 'parseSignatureHelp'.
                {"hover", {{"contentFormat", {"markdown", "plaintext"}}}},
                // Snippets are not supported: without tab stops to move
                // between, their placeholders would have to be erased by hand.
                {"completion", {
                    {"completionItem", {
                        {"snippetSupport", false},
                        {"insertReplaceSupport", true},
                        {"labelDetailsSupport", true},
                        // rust-analyzer offers automatic imports only with this.
                        {"resolveSupport", {{"properties", {"additionalTextEdits", "detail"}}}},
                        {"documentationFormat", {"markdown", "plaintext"}},
                    }},
                    {"completionList", {{"itemDefaults", {"editRange", "insertTextFormat", "data"}}}},
                    {"contextSupport", true},
                }},
                {"signatureHelp", {
                    {"signatureInformation", {
                        {"documentationFormat", {"markdown", "plaintext"}},
                        {"parameterInformation", {{"labelOffsetSupport", true}}},
                        {"activeParameterSupport", true},
                    }},
                    {"contextSupport", true},
                }},
            }},
            {"workspace", {
                {"configuration", true},
                {"workspaceFolders", true},
                {"symbol", json::object()},
                {"applyEdit", true},
                {"executeCommand", json::object()},
                // File operations are not supported, so servers don't send them.
                {"workspaceEdit", {
                    {"documentChanges", true},
                    {"resourceOperations", json::array()},
                    {"failureHandling", "abort"},
                }},
            }},
            {"window", {
                {"workDoneProgress", false},
            }},
        }},
        // clangd's pre-LSP 3.17 extension for the same purpose as 'positionEncodings'.
        {"offsetEncoding", {"utf-8", "utf-16"}},
    };
    if (!opts.initializationOptions.is_null())
        params["initializationOptions"] = opts.initializationOptions;

    long id = nextId++;
    pending[id] = [this] (const json &result, const json &error) {
        if (!error.is_null() || !result.is_object())
        {
            log("initialization failed: " + error.dump());
            return;
        }
        serverCapabilities = result.value("capabilities", json::object());
        std::string enc = serverCapabilities.value("positionEncoding", "");
        if (enc.empty())
            enc = result.value("offsetEncoding", "");
        encoding = enc == "utf-8" ? PositionEncoding::UTF8 : PositionEncoding::UTF16;
        send({{"jsonrpc", "2.0"}, {"method", "initialized"}, {"params", json::object()}}, true);
        currentState = State::Running;
        auto queued = std::move(queuedOutgoing);
        queuedOutgoing.clear();
        for (auto &body : queued)
            if (!process->write(frameMessage(body)))
                log("failed to write to the server");
        if (onInitialized)
            onInitialized();
    };
    send({{"jsonrpc", "2.0"}, {"id", id}, {"method", "initialize"}, {"params", std::move(params)}}, true);
}

/////////////////////////////////////////////////////////////////////////
// Incoming messages

void Client::log(const std::string &line)
{
    if (onLog)
        onLog(line);
}

void Client::processIncoming()
{
    std::deque<std::string> messages, lines;
    bool finished;
    {
        std::lock_guard<std::mutex> lock(mutex);
        messages.swap(incoming);
        lines.swap(logLines);
        finished = readerFinished;
    }
    for (auto &line : lines)
        log(line);
    for (auto &body : messages)
    {
        try
        {
            handleMessage(json::parse(body));
        }
        catch (const std::exception &e)
        {
            log(std::string("error processing a message: ") + e.what());
        }
    }
    if (finished && !exitReported)
    {
        exitReported = true;
        currentState = State::Exited;
        // Fail pending requests so that nobody waits for them forever.
        auto handlers = std::move(pending);
        pending.clear();
        json error = {{"code", -32097}, {"message", "server exited"}};
        for (auto &[id, handler] : handlers)
            handler(nullptr, error);
        log("the server has exited");
        if (onExit)
            onExit();
    }
}

void Client::handleMessage(const json &msg)
{
    if (!msg.is_object())
        return;
    auto method = msg.find("method");
    auto id = msg.find("id");
    if (method == msg.end())
    {
        // Response.
        if (id == msg.end() || !id->is_number_integer())
            return;
        auto it = pending.find(id->get<long>());
        if (it == pending.end())
            return;
        auto handler = std::move(it->second);
        pending.erase(it);
        auto result = msg.find("result");
        auto error = msg.find("error");
        handler( result != msg.end() ? *result : json(),
                 error != msg.end() ? *error : json() );
        return;
    }
    if (!method->is_string())
        return;
    const std::string &name = method->get_ref<const std::string &>();
    static const json emptyParams = json::object();
    auto paramsIt = msg.find("params");
    const json &params = paramsIt != msg.end() ? *paramsIt : emptyParams;
    if (id != msg.end())
    {
        // Request from the server. It must always be answered.
        bool unknown = false;
        json result = handleServerRequest(name, params, unknown);
        json response = {{"jsonrpc", "2.0"}, {"id", *id}};
        if (unknown)
            response["error"] = {{"code", -32601}, {"message", "method not found: " + name}};
        else
            response["result"] = std::move(result);
        send(response, true);
        return;
    }
    if (name == "window/logMessage" || name == "window/showMessage")
        log(params.value("message", ""));
    else if (onNotification)
        onNotification(name, params);
}

json Client::handleServerRequest(const std::string &method, const json &params, bool &unknown)
{
    if (method == "workspace/configuration")
    {
        // We have no settings to offer: one null per requested item.
        json result = json::array();
        if (auto items = params.find("items"); items != params.end() && items->is_array())
            for (size_t i = 0; i < items->size(); ++i)
                result.push_back(nullptr);
        return result;
    }
    if (method == "workspace/workspaceFolders")
        return json::array({{{"uri", pathToUri(opts.rootPath)}, {"name", opts.rootPath}}});
    if (method == "workspace/applyEdit")
    {
        std::string failure = "not supported";
        bool applied = false;
        if (onApplyEdit)
        {
            failure.clear();
            static const json empty = json::object();
            auto edit = params.find("edit");
            applied = onApplyEdit(edit != params.end() ? *edit : empty, failure);
        }
        json result = {{"applied", applied}};
        if (!applied && !failure.empty())
            result["failureReason"] = failure;
        return result;
    }
    if ( method == "window/workDoneProgress/create" ||
         method == "client/registerCapability" ||
         method == "client/unregisterCapability" ||
         method == "window/showMessageRequest" ||
         method == "workspace/semanticTokens/refresh" ||
         method == "workspace/inlayHint/refresh" ||
         method == "workspace/codeLens/refresh" ||
         method == "workspace/diagnostic/refresh" )
        return nullptr;
    unknown = true;
    return nullptr;
}

/////////////////////////////////////////////////////////////////////////
// Shutdown

void Client::stop(int timeoutMs)
{
    using namespace std::chrono;
    auto deadline = steady_clock::now() + milliseconds(timeoutMs);
    auto remainingMs = [&] {
        return (int) std::max<long long>(0, duration_cast<milliseconds>(deadline - steady_clock::now()).count());
    };
    if (currentState == State::Running)
    {
        bool done = false;
        request("shutdown", nullptr, [&] (const json &, const json &) { done = true; });
        while (!done && remainingMs() > 0 && currentState == State::Running)
        {
            processIncoming();
            usleep(10*1000);
        }
        notify("exit", nullptr);
    }
    currentState = State::Exited;
    if (process)
    {
        process->closeStdin();
        if (!process->waitForExit(remainingMs()))
            process->terminate(200);
    }
    joinThreads();
    pending.clear();
}

} // namespace lsp
} // namespace turbo
