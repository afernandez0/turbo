#ifndef TURBO_LSP_CLIENT_H
#define TURBO_LSP_CLIENT_H

#include <turbo/lsp/protocol.h>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace turbo {
namespace lsp {

class Process;

// A connection to a language server.
//
// The server's output is read by background threads. Everything else,
// including all callbacks, happens on the thread that invokes the public
// methods (the main thread), mostly from within 'processIncoming'.
class Client
{
public:

    enum class State
    {
        Initializing, // 'initialize' was sent; requests and notifications get queued.
        Running,
        Exited,
    };

    // 'result' is null if the server returned an error, in which case
    // 'error' holds the JSON-RPC error object.
    using ResponseHandler = std::function<void (const json &result, const json &error)>;

    struct Options
    {
        std::string name; // Used in log messages.
        std::vector<std::string> command;
        std::string rootPath; // Absolute path of the workspace folder.
        json initializationOptions;
        // Invoked from a background thread when there is incoming data to
        // be processed with 'processIncoming'. Must be thread-safe.
        std::function<void ()> wakeUp;
    };

    // Spawns the server and sends the 'initialize' request. Returns null and
    // fills 'error' if the server could not be started.
    static std::unique_ptr<Client> start(Options options, std::string &error);

    // Kills the server without a graceful shutdown. See also 'stop'.
    ~Client();

    State state() const noexcept { return currentState; }
    const std::string &name() const noexcept { return opts.name; }
    const std::string &rootPath() const noexcept { return opts.rootPath; }
    const json &capabilities() const noexcept { return serverCapabilities; }
    PositionEncoding positionEncoding() const noexcept { return encoding; }

    // Messages sent before the server is initialized are queued and sent
    // once it is. 'handler' may be empty.
    void request(const std::string &method, json params, ResponseHandler handler = {});
    void notify(const std::string &method, json params);

    // Dispatches incoming messages and log lines. Must be invoked regularly,
    // or at least whenever 'Options::wakeUp' has been invoked.
    void processIncoming();

    // Graceful shutdown: sends 'shutdown' and 'exit' and waits up to
    // 'timeoutMs' for the server to exit before killing it. Blocking.
    void stop(int timeoutMs);

    // Callbacks. All of them are invoked from 'processIncoming'.
    std::function<void ()> onInitialized;
    std::function<void (const std::string &method, const json &params)> onNotification;
    std::function<void (const std::string &line)> onLog;
    std::function<void ()> onExit;
    // Handles 'workspace/applyEdit' requests: applies 'edit' (a
    // 'WorkspaceEdit') and returns whether it succeeded, or fills
    // 'failure'. If empty, such requests are rejected.
    std::function<bool (const json &edit, std::string &failure)> onApplyEdit;

private:

    Options opts;
    std::unique_ptr<Process> process;
    std::thread stdoutThread, stderrThread;

    State currentState {State::Initializing};
    json serverCapabilities = json::object();
    PositionEncoding encoding {PositionEncoding::UTF16};
    long nextId {1};
    std::unordered_map<long, ResponseHandler> pending;
    std::vector<std::string> queuedOutgoing; // Bodies waiting for initialization.

    // Shared with the reader threads.
    std::mutex mutex;
    std::deque<std::string> incoming;
    std::deque<std::string> logLines;
    bool readerFinished {false};
    bool exitReported {false};

    Client(Options options) noexcept;

    void readStdout();
    void readStderr();
    void pushIncoming(std::string msg, bool isLog);

    void send(const json &msg, bool bypassQueue = false);
    void sendInitialize();
    void handleMessage(const json &msg);
    json handleServerRequest(const std::string &method, const json &params, bool &unknown);
    void log(const std::string &line);
    void joinThreads() noexcept;
};

} // namespace lsp
} // namespace turbo

#endif // TURBO_LSP_CLIENT_H
