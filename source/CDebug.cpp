#include "stdafx.h"
#include "CDebug.h"
#include "CleoBase.h"

CDebug Debug;
using namespace CLEO;

// Replaces the user name in ALL Windows profile paths found in the message with [redacted].
// Returns the message unchanged when it contains no profile path.
static std::string RedactUserName(const char* msg)
{
    if (msg == nullptr) return {};

    static constexpr char UserSegment[] = "users";
    static constexpr size_t UserLength  = sizeof(UserSegment) - 1;

    // characters that end the user name, or a path as it appears in a log message
    static const char* NameEndChars = "\\/*\"<>:|?\r\n";
    static const char* PathEndChars = " \t\r\n\"'()[]{},;<>";

    const auto isSep = [](char c) { return c == '\\' || c == '/'; };

    // True when the "users" segment at usersPos is the root directory of an absolute Windows path:
    //   C:\Users\<name>, C:/Users/<name>, \\server\Users\<name>, \\?\C:\Users\<name>, \\.\C:\Users\<name>
    // Relative paths (foo\users\, src/users/) and URLs (example.com/users/) do not match.
    const auto isProfileRoot = [&](const std::string& lower, size_t usersPos) {
        const size_t separator = usersPos + UserLength; // the character right after "users"

        // the segment must be preceded and followed by a path separator
        if (usersPos == 0 || !isSep(lower[usersPos - 1]) || separator >= lower.length() || !isSep(lower[separator]))
        {
            return false;
        }

        // find where the path containing the segment begins
        size_t start = usersPos - 1; // the separator right before "users"
        while (start > 0 && strchr(PathEndChars, lower[start - 1]) == nullptr)
            start--;

        // <drive>:\Users\<name> (lower is already lowercased, so a single range covers the letter)
        if (usersPos - start == 3 && lower[usersPos - 2] == ':' && lower[usersPos - 3] >= 'a' &&
            lower[usersPos - 3] <= 'z')
        {
            return true;
        }

        // \\?\<drive>:\Users\ and \\.\<drive>:\Users\ (device and long path prefixes)
        if (usersPos - start == 7 && lower[usersPos - 2] == ':' && lower[usersPos - 3] >= 'a' &&
            lower[usersPos - 3] <= 'z' && isSep(lower[usersPos - 4]) &&
            (lower[usersPos - 5] == '?' || lower[usersPos - 5] == '.') && isSep(lower[usersPos - 6]) &&
            isSep(lower[usersPos - 7]))
        {
            return true;
        }

        // \\server\Users\ - the server name must be the first component of the path
        if (isSep(lower[start]) && isSep(lower[start + 1]))
        {
            for (size_t i = start + 2; i < usersPos - 1; i++)
            {
                if (isSep(lower[i]) || strchr(PathEndChars, lower[i]) != nullptr) return false;
            }
            return true;
        }

        return false;
    };

    const std::string text = msg;

    std::string result;
    size_t copied     = 0;
    size_t searchFrom = 0;

    // case-insensitive search
    std::string lower = text;
    StringToLower(lower);

    // scan the line, replacing the name with [redacted]
    while (searchFrom < lower.length())
    {
        const size_t users = lower.find(UserSegment, searchFrom);
        if (users == std::string::npos) break;

        searchFrom = users + 1;

        if (!isProfileRoot(lower, users)) continue; // not a Windows profile path

        const size_t nameBegin = users + UserLength + 1; // the character right after "users\"

        // find where the username ends
        size_t nameEnd = lower.find_first_of(NameEndChars, nameBegin);
        if (nameEnd == std::string::npos) nameEnd = lower.length();
        if (nameEnd == nameBegin) continue; // empty name

        // append [redacted] and the preceding text to the result
        result.append(text, copied, nameBegin - copied);
        result.append("[redacted]");

        copied     = nameEnd;
        searchFrom = nameEnd;
    }

    if (copied == 0) return text; // no profile path

    result.append(text, copied, std::string::npos);
    return result;
}

void CDebug::Trace(CLEO::eLogLevel level, const char* msg)
{
    // censor user name in paths like "C:\Users\xxx\Documents..."
    const std::string redactedMsg = RedactUserName(msg);

    msg = redactedMsg.c_str();

    // output to console
#ifdef _DEBUG
    OutputDebugString(msg);
    OutputDebugString("\n");
#endif

    // output to log file
    {
        std::lock_guard<std::mutex> guard(mutex);

        if (m_hFile.good())
        {
            // time stamp
            SYSTEMTIME t;
            GetLocalTime(&t);
            // void(__stdcall * GTA_GetLocalTime)(LPSYSTEMTIME lpSystemTime) = memory_pointer(0x0081E514); // use ingame
            // function instead as GetLocalTime seems to be considered suspicious by some AV software
            // GTA_GetLocalTime(&t);

            char timestampStr[32];
            sprintf_s(
                timestampStr, "%02d/%02d/%04d %02d:%02d:%02d.%03d ", t.wDay, t.wMonth, t.wYear, t.wHour, t.wMinute,
                t.wSecond, t.wMilliseconds
            );
            m_hFile << timestampStr;

            // add separator line if frame rendered since last log entry
            if (lastFrame != CTimer::m_FrameCounter)
            {
                m_hFile << std::endl << timestampStr;
                lastFrame = CTimer::m_FrameCounter;
            }

            // message
            auto message = std::string(msg);
            StringRemoveFormatting(message);
            m_hFile << message.c_str();

            m_hFile << std::endl;
        }

        // release the scoped mutex
    }

    // running callbacks after the mutex is released to avoid the deadlock
    if (CleoInstance.IsStarted())
    {
        for (void* func : CleoInstance.GetCallbacks(eCallbackId::Log))
        {
            typedef void WINAPI callback(eLogLevel, const char*);
            ((callback*)func)(level, msg);
        }
    }
}
