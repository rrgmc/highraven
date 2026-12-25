#include "hook/HandOver.h"

#include "hook/HookAncestors.h"
#include "hook/HookJson.h"
#include "hook/HookOptions.h"
#include "hook/HookPaths.h"
#include "hook/HookSocket.h"
#include "hook/HookSystem.h"

#include <highraven/Version.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace highraven
{

namespace
{

// "<64 digits>", as Watcher writes it: it goes into the header of a request as it is.
bool isQuotedToken(std::string_view text)
{
    return text.size() == 66 && text.front() == '"' && text.back() == '"' &&
           text.find_first_not_of("0123456789abcdef", 1) == text.size() - 1;
}

} // namespace

HookEndpoint HookEndpoint::read(const HookPaths &paths)
{
    HookEndpoint endpoint;
    const auto text = hookReadFile(paths.watcherEndpointFile(), 64 * 1024);
    if (!text)
        return endpoint;
    const std::string_view object = jsonObject(*text);
    endpoint.stopped = jsonField(object, "stopped") == "true";
    const std::string port(jsonField(object, "port").value_or("0"));
    const long number = std::strtol(port.c_str(), nullptr, 10);
    const std::string_view token = jsonField(object, "token").value_or("");
    if (number > 0 && number <= 65535 && isQuotedToken(token)) {
        endpoint.port = static_cast<std::uint16_t>(number);
        endpoint.token = token.substr(1, token.size() - 2);
    }
    return endpoint;
}

std::filesystem::path hookWatcherToStart(const std::filesystem::path &file)
{
    const auto text = hookReadFile(file, 64 * 1024);
    if (!text)
        return {};
    const auto name = jsonText(jsonField(jsonObject(*text), "program").value_or(""));
    if (!name || name->empty())
        return {};
    std::filesystem::path program(std::u8string(name->begin(), name->end()));
    std::error_code error;
    if (!program.is_absolute() || !std::filesystem::is_regular_file(program, error))
        return {};
    return program.make_preferred();
}

std::string isoTime(std::int64_t microseconds)
{
    using namespace std::chrono;
    const sys_time<std::chrono::microseconds> time{std::chrono::microseconds(microseconds)};
    const sys_days day = floor<days>(time);
    const year_month_day date(day);
    const hh_mm_ss clock(time - day);
    char text[40];
    std::snprintf(
        text, sizeof text, "%04d-%02u-%02uT%02d:%02d:%02d.%06dZ", static_cast<int>(date.year()),
        static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()),
        static_cast<int>(clock.hours().count()), static_cast<int>(clock.minutes().count()),
        static_cast<int>(clock.seconds().count()), static_cast<int>(clock.subseconds().count()));
    return text;
}

std::string handOverBody(const HookOptions &options, const std::string &id, std::int64_t at,
                         const std::vector<HookProcess> &ancestors, std::string_view input)
{
    std::string body = "{\"id\":" + jsonString(id) + ",\"at\":" + jsonString(isoTime(at)) +
                       ",\"agent\":" + jsonString(options.agent);
    // One agent can have been started by another, whose variables say nothing of its sessions.
    const bool isClaude = options.agent == "claude";
    const auto ofClaude = [isClaude](const char *name) {
        return isClaude ? hookVariable(name) : std::nullopt;
    };
    if (const auto folder =
            options.agent == "codex" ? hookVariable("CODEX_HOME") : ofClaude("CLAUDE_CONFIG_DIR"))
        body += ",\"config_dir\":" + jsonString(*folder);
    const auto remote = ofClaude("CLAUDE_CODE_BRIDGE_SESSION_ID");
    body += ",\"remote_control\":";
    body += remote ? "true" : "false";
    if (remote)
        body += ",\"remote_session\":" + jsonString(*remote);
    if (const auto session = ofClaude("CLAUDE_CODE_HOST_SESSION_ID"))
        body += ",\"app_session\":" + jsonString(*session);
    // The sign-in of the desktop app. A session that its session starts inherits these too, and
    // then they are not its own: Watcher tells the two apart by the processes.
    if (const auto email = ofClaude("CLAUDE_CODE_USER_EMAIL")) {
        body += ",\"app_account\":{\"email\":" + jsonString(*email);
        if (const auto organization = ofClaude("CLAUDE_CODE_ORGANIZATION_UUID"))
            body += ",\"organization\":" + jsonString(*organization);
        body += '}';
    }
    if (!ancestors.empty()) {
        body += ",\"processes\":[";
        for (const HookProcess &process : ancestors) {
            if (body.back() != '[')
                body += ',';
            body += "{\"id\":" + std::to_string(process.id) +
                    ",\"started\":" + jsonString(process.started) +
                    ",\"program\":" + jsonString(process.program) + '}';
        }
        body += ']';
        if (const std::string place = hookProcessPlace(); !place.empty())
            body += ",\"process_place\":" + jsonString(place);
    }
    body += ",\"version\":" + jsonString(kVersion) + ",\"input\":";
    body += input;
    return body + '}';
}

std::string statusLineInput(std::string_view input)
{
    const std::string_view session = jsonField(input, "conversation_id").value_or("");
    if (session.size() < 3 || session.front() != '"')
        return {};
    // Left out when there is none.
    const bool waits = jsonField(input, "tool_confirmation_pending") == "true";
    std::string text = R"({"hookEventName":"StatusLine","conversationId":)";
    text += session;
    text += R"(,"toolConfirmationPending":)";
    return text + (waits ? "true}" : "false}");
}

HandOverResult handOver(const HookEndpoint &endpoint, std::string_view body, std::int64_t deadline,
                        int *status)
{
    *status = 0;
    if (endpoint.port == 0)
        return HandOverResult::NoAnswer;
    HookSocket socket;
    if (!socket.connect(endpoint.port, deadline))
        return HandOverResult::NoAnswer;
    std::string request =
        "POST /hook HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer " + endpoint.token +
        "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) +
        "\r\nConnection: close\r\n\r\n";
    request += body;
    // A refusal can come before all of it is sent, so the answer is read in any case.
    const bool sent = socket.send(request, deadline);

    // "HTTP/1.1 202"
    std::string answer;
    char buffer[256];
    while (answer.size() < 12) {
        const std::size_t count = socket.receive(buffer, sizeof buffer, deadline);
        if (count == 0)
            return HandOverResult::NoAnswer;
        answer.append(buffer, count);
    }
    *status = answer.starts_with("HTTP/1.") ? std::atoi(answer.c_str() + 9) : 0;
    return sent && *status == 202 ? HandOverResult::Taken : HandOverResult::Refused;
}

} // namespace highraven
