// Some optional utilities usefull when creating CLEO plugins
//
// Add following lines to "Preprocesor Definitions":
//   TARGET_NAME=R"($(TargetName))"
//

#pragma once
#include "CLEO.h"
#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace CLEO
{
    // WakeTime value that parks a script forever. CScriptEngine::HOOK_ProcessScript skips such a script.
    // Set by TrySuspendScript and preserved across save/load.
    constexpr DWORD Suspended_Wake_Time = 0xFFFFFFFF;

    static bool IsLegacyScript(CLEO::CRunningScript* script)
    {
        return CLEO_GetScriptVersion(script) < CLEO_VER_5;
    }

    // "Plugins\StrictValidation" config value:
    //   0 - never validate (legacy .cs4-like behavior)
    //   1 - always validate
    //   2 - validate only scripts with debug mode enabled (debug_on opcode, or "General\DebugMode" config)
    static bool IsStrictValidation(CLEO::CRunningScript* script)
    {
        if (script == nullptr || IsLegacyScript(script)) return false;

        switch (CLEO_GetConfigInt("StrictValidation", 2))
        {
        case 1:
            return true;
        case 2:
            return CLEO_GetScriptDebugMode(script) != 0;
        default:
            return false; // 0, or unknown value
        }
    }

    static std::string StringPrintfV(const char* format, va_list args)
    {
        auto len = std::vsnprintf(nullptr, 0, format, args);

        if (len <= 0) return {}; // empty or encoding error

        std::string result;
        result.resize(len);

        std::vsnprintf(result.data(), result.length() + 1, format, args);

        return std::move(result);
    }

    static std::string StringPrintf(const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        auto result = StringPrintfV(format, args);
        va_end(args);
        return result;
    }

    static void StringAppendNum(std::string& dest, int number, int padLen = 0)
    {
        static char buff[16];

        if (number < 0)
        {
            dest.push_back('-');
            padLen--;
            number = -number;
        }

        int i = 0;
        do
        {
            buff[i] = '0' + (number % 10);
            number /= 10;
            i++;
            padLen--;
        } while (number != 0 || padLen > 0);

        dest.reserve(dest.length() + i);
        while (i > 0)
        {
            i--;
            dest.push_back(buff[i]);
        }
    }

    static void StringAppendHex(std::string& dest, DWORD number, int padLen = 0)
    {
        static const char digits[] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'};
        static char buff[16];

        int i = 0;
        do
        {
            buff[i] = digits[number & 0xF];
            number >>= 4; // 4 bits peer hex digit
            i++;
            padLen--;
        } while (number != 0 || padLen > 0);

        dest.reserve(dest.length() + i);
        while (i > 0)
        {
            i--;
            dest.push_back(buff[i]);
        }
    }

    static void StringAppendFloat(std::string& dest, float number, int padLen = 0)
    {
        static char buff[64];
        auto useGeneralFormat = fabsf(number) > 1000000.0f || (number != 0.0f && fabsf(number) < 0.000001f);
        int len               = sprintf_s(buff, useGeneralFormat ? "%G" : "%F", number);

        // cut trailing zeros
        if (len > 2)
        {
            int posNonZero = -1;
            for (auto i = len - 1; i >= 0; i--)
            {
                if (buff[i] == '.')
                {
                    if (posNonZero != -1)
                        len = posNonZero;
                    else
                        len = i + 1; // keep one zero after decimal point
                    len++;           // index to length
                    buff[len] = '\0';
                    break;
                }

                if (posNonZero == -1 && buff[i] != '0') posNonZero = i;
            }
        }

        padLen -= len;
        while (padLen > 0)
        {
            dest += ' ';
            padLen--;
        }

        dest += buff;
    }

    static bool StringStartsWith(const std::string_view str, const std::string_view prefix, bool caseSensitive = true)
    {
        if (str.length() < prefix.length())
        {
            return false;
        }

        if (caseSensitive)
        {
            return strncmp(str.data(), prefix.data(), prefix.length()) == 0;
        }
        else
        {
            return _strnicmp(str.data(), prefix.data(), prefix.length()) == 0;
        }
    }

    static bool StringEndsWith(const std::string_view str, const std::string_view suffix, bool caseSensitive = true)
    {
        if (str.length() < suffix.length())
        {
            return false;
        }

        if (caseSensitive)
        {
            return strncmp(&str.back() + 1 - suffix.length(), suffix.data(), suffix.length()) == 0;
        }
        else
        {
            return _strnicmp(&str.back() + 1 - suffix.length(), suffix.data(), suffix.length()) == 0;
        }
    }

    static void StringSplit(
        const std::string_view str, const std::string_view delimiters, std::vector<std::string>& output
    )
    {
        size_t prevPos = 0;
        while (true)
        {
            size_t pos = str.find_first_of(delimiters, prevPos);

            if (pos == std::string::npos)
            {
                if (strlen(str.data() + prevPos) > 0)
                {
                    output.emplace_back(str.data() + prevPos);
                }
                break;
            }
            else
            {
                if (pos - prevPos > 0)
                {
                    output.emplace_back(str.data() + prevPos, pos - prevPos);
                }
                prevPos = pos + 1;
            }
        }
    }

    // erase GTA's text formatting sequences like ~r~
    static void StringRemoveFormatting(std::string& str)
    {
        size_t pos = 0;
        while (true)
        {
            pos = str.find('~', pos);
            if (pos == std::string::npos ||
                (pos + 2) >= str.length()) // not enought characters left for formatting sequence
            {
                break;
            }

            if (str[pos + 2] != '~')
            {
                pos++;
                continue;
            }

            switch (str[pos + 1])
            {
            case 'n':
            case 'N':
                str.replace(pos, 3, "\n");
                break;

            default:
                str.erase(pos, 3);
                break;
            }
        }
    }

    static void StringToLower(std::string& str)
    {
        std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) { return tolower(c); });
    }

    // remove white characters from left hand side of the string
    static void StringTrimLeft(std::string& str)
    {
        auto it = std::find_if(str.begin(), str.end(), [](char c) {
            return c != ' ' && c != '\t' && c != '\v' && c != '\r' && c != '\n' && c != '\f';
        });
        str.erase(str.begin(), it);
    }

    // remove white characters from right hand side of the string
    static void StringTrimRight(std::string& str)
    {
        auto it = std::find_if(str.rbegin(), str.rend(), [](char c) {
            return c != ' ' && c != '\t' && c != '\v' && c != '\r' && c != '\n' && c != '\f';
        });
        str.erase(it.base(), str.end());
    }

    // remove white characters at each end of the string
    static void StringTrim(std::string& str)
    {
        StringTrimRight(str);
        StringTrimLeft(str);
    }

    static std::string ScriptInfoStr(CLEO::CRunningScript* thread)
    {
        std::string info(1024, '\0');
        CLEO_GetScriptInfoStr(thread, true, info.data(), info.length());
        return std::move(info);
    }

    // Normalize a file path:
    // - convert '/' separators to '\\'
    // - preserve the UNC prefix (`\\Server\share`)
    // - remove doubled separators
    // - collapse parent directory references (`dir\..\`, `dir\..`)
    // - trim path separators at the front and back
    // - keep `%VAR%` text as is: CLEO never expands environment variables (CLEO 4 parity)
    static void FilepathNormalize(std::string& path)
    {
        if (path.empty()) return;

        std::replace(path.begin(), path.end(), '/', '\\');

        // detect and preserve UNC path prefix (e.g. \\Server\share\file.txt)
        bool isUNC = StringStartsWith(path, "\\\\", false);
        if (isUNC)
        {
            path.erase(0, 2); // temporarily remove UNC prefix
        }

        // remove doubled separators
        size_t pos;
        while ((pos = path.find("\\\\")) != std::string::npos)
        {
            path.erase(pos, 1);
        }

        // collapse references to parent directory
        const auto ParentRef    = "\\..\\";
        const auto ParentRefLen = 4;

        size_t refPos = path.find(ParentRef);
        while (refPos != std::string::npos && refPos > 0)
        {
            size_t parentPos = path.rfind('\\', refPos - 1); // find start of parent dir name

            if (parentPos == std::string::npos) // no more separators, so parent has to be root dir
            {
                parentPos = 0;
                refPos += 1; // remove following separator too
            }

            if (_strnicmp(path.c_str() + parentPos, "..\\", 3) == 0)
            {
                break; // parent directory is reference to parent directory too
            }

            path.replace(
                parentPos, (refPos - parentPos) + ParentRefLen - 1, ""
            ); // remove parent dir along with following \\..

            refPos = path.find(ParentRef); // find next
        }

        // trim separators
        while (!path.empty() && path.front() == '\\')
            path.erase(0, 1);
        while (!path.empty() && path.back() == '\\')
            path.pop_back();

        // restore UNC prefix
        if (isUNC)
        {
            path.insert(0, "\\\\");
        }
    }

    // strip parent prefix from filepath if present
    // 1. FilepathRemoveParent("C:\game\cleo\1.cs", "C:\game") => cleo\1.cs
    // 2. FilepathRemoveParent("C:cleo\1.cs", "C:") => cleo\1.cs
    static void FilepathRemoveParent(std::string& path, const std::string_view base)
    {
        if (path.length() < base.length()) return; // can not hold that prefix
        if (!StringStartsWith(path, base, false)) return;
        if (path.length() > base.length() && path[base.length()] != '\\' && path[base.length() - 1] != ':')
            return; // just similar base

        auto to = base.length();
        if (path[to] == '\\')
        {
            // remove path separator too if present
            to += 1;
        }
        path.replace(0, to, "");
    }

    // get path without last file/directory element
    static const std::string_view FilepathGetParent(const std::string_view str)
    {
        auto separatorPos = str.find_last_of('\\');

        if (separatorPos == std::string::npos)
        {
            return {};
        }

        return std::string_view(str.data(), separatorPos);
    }

    // is normalized file path inside allowed directories (game root or user files)?
    // input path is expected to be absolute or relative to game directory
    static bool FilepathIsSafe(CLEO::CRunningScript* thread, const char* path)
    {
        if (path == nullptr) return false;                       // reject null path
        if (StringStartsWith(path, "\\\\", false)) return false; // reject UNC and device paths

        std::string resolved;
        if (std::filesystem::path(path).is_relative())
        {
            resolved = CLEO_GetGameDirectory();
            resolved += '\\';
            resolved += path;
        }
        else
        {
            resolved = path;
        }

        FilepathNormalize(resolved);

        // returns true if resolved path starts with dir and is either exactly the same or has separator after that
        const auto checkDir = [&](const char* dir) {
            if (!StringStartsWith(resolved, dir, false)) return false;
            return (resolved.length() == strlen(dir) || resolved[strlen(dir)] == '\\');
        };

        // path must be inside game/user dirs
        return (checkDir(CLEO_GetGameDirectory()) || checkDir(CLEO_GetUserDirectory()));
    }

    static bool IsPlayerIdValid(int id)
    {
        switch (id)
        {
        case -1: // player in focus
        case 0:  // player 1
        case 1:  // player 2
            return true;
        }

        return false;
    }

    static const char* TraceVArg(CLEO::eLogLevel level, const char* format, va_list args)
    {
        static char szBuf[1024];
        // Format and truncate the message if needed to avoid the game crashing.
        _vsnprintf_s(szBuf, sizeof(szBuf), _TRUNCATE, format, args);
        CLEO_Log(level, szBuf);
        return szBuf;
    }

    static void Trace(CLEO::eLogLevel level, const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        TraceVArg(level, format, args);
        va_end(args);
    }

    static void Trace(const CLEO::CRunningScript* thread, CLEO::eLogLevel level, const char* format, ...)
    {
        if (thread != nullptr && CLEO_GetScriptVersion(thread) < CLEO::eCLEO_Version::CLEO_VER_5)
        {
            return; // do not log this in older versions
        }

        va_list args;
        va_start(args, format);
        TraceVArg(level, format, args);
        va_end(args);
    }

    // Suppress error boxes for automated runs (CI, e2e, unit tests)
    // Run the game with env variable CLEO_NO_ERROR_DIALOGS=1, e.g. CLEO_NO_ERROR_DIALOGS=1 gta_sa.exe
    static bool AreErrorDialogsSuppressed()
    {
        char value[2] = {}; // "1" + null terminator
        auto len      = GetEnvironmentVariableA("CLEO_NO_ERROR_DIALOGS", value, sizeof(value));

        return len == 1 && value[0] == '1';
    }

    // Log and display an error message
    static void ShowError(const char* msg)
    {
        if (msg == nullptr) return;

        CLEO_Log(CLEO::eLogLevel::Error, msg);

        if (AreErrorDialogsSuppressed()) return; // log file only

        auto mainWnd    = *(HWND*)0x00C8CF88; // PluginSDK: RsGlobal.ps->window
        bool fullscreen = mainWnd != nullptr && (GetWindowLong(mainWnd, GWL_STYLE) & (WS_BORDER | WS_CAPTION)) == 0;

        if (fullscreen)
        {
            PostMessage(mainWnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
            ShowWindow(mainWnd, SW_MINIMIZE);
        }

        auto caption = StringPrintf("CLEO v%s", CLEO_GetVersionStr());
        MessageBoxA(NULL, msg, caption.c_str(), MB_SYSTEMMODAL | MB_TOPMOST | MB_ICONERROR | MB_OK);

        if (fullscreen)
        {
            PostMessage(mainWnd, WM_SYSCOMMAND, SC_RESTORE, 0);
            ShowWindow(mainWnd, SW_RESTORE);
        }
    }

    static OpcodeResult TrySuspendScript(CLEO::CRunningScript* thread, bool canBeDisabled, const char* format, ...)
    {
        if (!CLEO_IsValidScriptPtr(thread))
        {
            // we can't suspend an ASI script, so inform it using the error result
            return OpcodeResult::OR_ERROR;
        }

        auto scriptInfo = ScriptInfoStr(thread);

        va_list args;
        va_start(args, format);
        auto details = StringPrintfV(format, args);
        va_end(args);

        std::string msg = StringPrintf("%s in script %s\nScript suspended.", details.c_str(), scriptInfo.c_str());

        if (canBeDisabled)
        {
            const char* hint =
                thread->IsCustom()
                    ? "\n\nTo ignore this error in the future, change the script extension to '.cs4'"
                    : "\n\nTo ignore this error in the future, set MainScmLegacyMode=4 in .cleo_config.ini";
            msg += hint;
        }

        ShowError(msg.c_str());

        // Park the script forever.
        // The cursor is mid-instruction now, resuming from here would most likely cause a crash
        thread->WakeTime = Suspended_Wake_Time;

        if (thread->bIsMission)
        {
            const auto CTheScripts_bAlreadyRunningAMissionScript = (BYTE*)0xA444B1;
            // reset mission script running flag to allow it to be started again after suspension
            *CTheScripts_bAlreadyRunningAMissionScript = 0;
        }
        return OpcodeResult::OR_INTERRUPT;
    }

    static bool PluginCheckCleoVersion()
    {
        auto ver = CLEO_GetVersion();

        if (ver < CLEO_VERSION)
        {
            auto msg = StringPrintf(
                "%s.cleo plugin requires CLEO.asi version %s or later! \nCurrent version is %s", TARGET_NAME,
                CLEO_VERSION_STR, CLEO_GetVersionStr()
            );
            ShowError(msg.c_str());
            return false;
        }

        return true;
    }

    const size_t MAX_PARAM_INFO_LEN = 32; // max length of "#N \"name\"" param info string

    // "#N \"name\"" of the script param already consumed
    static std::string GetParamInfo()
    {
        std::string info;
        info.resize(MAX_PARAM_INFO_LEN);
        CLEO_GetScriptParamInfoStr(0, info.data(), info.length());
        return info;
    }

    // "#N \"name\"" of the script param peeked, not consumed yet
    static std::string GetPeekedParamInfo()
    {
        std::string info;
        info.resize(MAX_PARAM_INFO_LEN);
        CLEO_GetScriptParamInfoStr(1, info.data(), info.length());
        return info;
    }

    struct StringParamBufferInfo
    {
        char* data                         = nullptr;
        int size                           = 0;
        BOOL needTerminator                = false;
        char paramInfo[MAX_PARAM_INFO_LEN] = {}; // "#N \"name\"" of this param, captured when it was read
    };

    class MemPatch
    {
        void* address = nullptr;
        std::vector<char> buffer;

      public:
        MemPatch() = default;

        MemPatch(void* src, size_t size) : address(src), buffer(size) { memcpy(buffer.data(), src, size); }

        inline void Apply() const
        {
            if (!buffer.empty())
            {
                memcpy(address, buffer.data(), buffer.size());
            }
        }

        inline void* GetAddress() const { return address; }
    };

    static MemPatch MemPatchJump(size_t position, void* jumpTarget)
    {
        MemPatch original((void*)position, 5);

        *(BYTE*)position = 0xE9; // asm: jmp
        position += sizeof(BYTE);

        *(DWORD*)position = (DWORD)jumpTarget - position - 4;

        return original;
    }

    static void* MemPatchCall(size_t position, void* newFunction)
    {
        *(BYTE*)position = 0xE8; // asm: call
        position += sizeof(BYTE);

        DWORD original    = *(DWORD*)position + position + 4;
        *(DWORD*)position = (DWORD)newFunction - position - 4;

        return (void*)original;
    }

    template <typename T> static StringList CreateStringList(const T& container)
    {
        StringList result;
        result.count   = 0;
        result.strings = nullptr;

        if (container.size() > 0)
        {
            result.strings = (char**)malloc(container.size() * sizeof(DWORD)); // array of pointers
            for (const std::string& s : container)
            {
                auto size = s.length() + 1; // and terminator character
                auto str  = (char*)malloc(size);
                memcpy(str, s.c_str(), size);

                result.strings[result.count] = str;
                result.count++;
            }
        }

        return result;
    }

// Log to file. Can be displayed on screen with change in .cleo_config.ini.
#define TRACE(format, ...)                                                                                             \
    {                                                                                                                  \
        CLEO::Trace(CLEO::eLogLevel::Default, format, __VA_ARGS__);                                                    \
    }
// Warning text on screen and in log file. Not displayed for scripts in 'legacy' mode.
#define LOG_WARNING(script, format, ...)                                                                               \
    {                                                                                                                  \
        CLEO::Trace(script, CLEO::eLogLevel::Error, format, __VA_ARGS__);                                              \
    }
// Log to file and show message box (could be suppressed).
#define SHOW_ERROR(...)                                                                                                \
    {                                                                                                                  \
        CLEO::ShowError(CLEO::StringPrintf(__VA_ARGS__).c_str());                                                      \
    }

#define SUSPEND(...)                                                                                                   \
    {                                                                                                                  \
        return CLEO::TrySuspendScript(thread, false, __VA_ARGS__);                                                     \
    }

#define SUSPEND_COMPAT(...)                                                                                            \
    {                                                                                                                  \
        if (CLEO::IsStrictValidation(thread))                                                                          \
        {                                                                                                              \
            return CLEO::TrySuspendScript(thread, true, __VA_ARGS__);                                                  \
        }                                                                                                              \
    }

#define SUSPEND_INPUT_TYPE(type)                                                                                       \
    SUSPEND_COMPAT(                                                                                                    \
        "Input argument %s expected to be " type ", got %s", CLEO::GetParamInfo().c_str(),                             \
        CLEO::ToKindStr(CLEO::_lastParamType, CLEO::_lastParamArrayType)                                               \
    );

#define SUSPEND_OUTPUT_TYPE(type)                                                                                      \
    SUSPEND_COMPAT(                                                                                                    \
        "Output argument %s expected to be " type " variable, got %s", CLEO::GetParamInfo().c_str(),                   \
        CLEO::ToKindStr(CLEO::_lastParamType, CLEO::_lastParamArrayType)                                               \
    );

    // used for validation of pointers received from scripts. First 64kb are for sure reserved by Windows.
    const size_t MinValidAddress = 0x10000;

#define OPCODE_VALIDATE_POINTER(x)                                                                                     \
    if ((size_t)x <= CLEO::MinValidAddress)                                                                            \
    {                                                                                                                  \
        SUSPEND("Invalid '0x%X' pointer argument", x);                                                                 \
    }

// Macros to use inside opcode handler functions. They perform type validation, print warnings and suspend the
// script on critical errors. Most expand to multiple lines, so they CAN NOT be used where a single code line is
// expected (like a brace-less 'if' body).
//
// Set command logical result.
#define OPCODE_CONDITION_RESULT(value) CLEO::CLEO_SetThreadCondResult(thread, value);

    // opcode param handling utils internal
    static SCRIPT_VAR* _paramsArray       = nullptr;
    static eDataType _lastParamType       = eDataType::DT_END;
    static eArrayType _lastParamArrayType = eArrayType::AT_NONE;

    static SCRIPT_VAR& _readParam(CRunningScript* thread)
    {
        _lastParamType      = thread->PeekDataType();
        _lastParamArrayType = thread->PeekArrayType();

        CLEO_RetrieveOpcodeParams(thread, 1);
        if (_paramsArray == nullptr) _paramsArray = CLEO_GetOpcodeParamsArray();
        return _paramsArray[0];
    }

    static SCRIPT_VAR& _readParamFloat(CRunningScript* thread)
    {
        auto& var = _readParam(thread);

        // people tend to use '0' instead '0.0' when providing literal float params in scripts
        // binary these are equal, so can be allowed
        if (var.dwParam == 0)
        {
            // pretend it was float type
            if (IsImmInteger(_lastParamType)) _lastParamType = eDataType::DT_FLOAT;
            if (_lastParamArrayType == eArrayType::AT_INT) _lastParamArrayType = eArrayType::AT_FLOAT;
        }

        return var;
    }

    static SCRIPT_VAR* _readParamVariable(CRunningScript* thread)
    {
        _lastParamType      = thread->PeekDataType();
        _lastParamArrayType = thread->PeekArrayType();

        return CLEO_GetPointerToScriptVariable(thread);
    }

    static StringParamBufferInfo _readParamStringInfo(CRunningScript* thread)
    {
        _lastParamType      = thread->PeekDataType();
        _lastParamArrayType = thread->PeekArrayType();

        StringParamBufferInfo result;
        CLEO_ReadStringParamWriteBuffer(thread, &result.data, &result.size, &result.needTerminator);
        CLEO_GetScriptParamInfoStr(0, result.paramInfo, sizeof(result.paramInfo));

        return result;
    }

    static void _writeParamPtr(CRunningScript* thread, void* valuePtr)
    {
        _lastParamType      = thread->PeekDataType();
        _lastParamArrayType = thread->PeekArrayType();

        if (_paramsArray == nullptr) _paramsArray = CLEO_GetOpcodeParamsArray();
        _paramsArray[0].pParam = valuePtr;
        CLEO_RecordOpcodeParams(thread, 1);
    }

    template <typename T> static void _writeParam(CRunningScript* thread, T value)
    {
        _lastParamType      = thread->PeekDataType();
        _lastParamArrayType = thread->PeekArrayType();

        if (_paramsArray == nullptr) _paramsArray = CLEO_GetOpcodeParamsArray();
        _paramsArray[0].dwParam = 0;
        memcpy(&_paramsArray[0], &value, sizeof(T));
        CLEO_RecordOpcodeParams(thread, 1);
    }

    static inline bool _paramWasInt(bool output = false)
    {
        if (_lastParamArrayType != eArrayType::AT_NONE) return _lastParamArrayType == eArrayType::AT_INT;
        if (IsVariable(_lastParamType)) return true;
        if (!output && IsImmInteger(_lastParamType)) return true;
        return false;
    }

    static inline bool _paramWasFloat(bool output = false)
    {
        if (_lastParamArrayType != eArrayType::AT_NONE) return _lastParamArrayType == eArrayType::AT_FLOAT;
        if (IsVariable(_lastParamType)) return true;
        if (!output && IsImmFloat(_lastParamType)) return true;
        return false;
    }

    static inline bool _paramWasString(bool output = false)
    {
        if (_lastParamArrayType != eArrayType::AT_NONE)
        {
            return _lastParamArrayType == eArrayType::AT_STRING || _lastParamArrayType == eArrayType::AT_TEXTLABEL ||
                   _lastParamArrayType == eArrayType::AT_INT; // pointer to output buffer
        }

        if (IsVarString(_lastParamType)) return true;
        if (output && IsImmInteger(_lastParamType)) return true; // allow writing strings into const addresses
        if (!output && IsImmString(_lastParamType)) return true;

        // pointer to output buffer
        if (IsVariable(_lastParamType)) return true;

        return false;
    }

    static inline bool _paramWasVariable()
    {
        return IsVariable(_lastParamType);
    }

    static const char* _readParamText(CRunningScript* thread, char* buffer, size_t bufferSize)
    {
        _lastParamType      = thread->PeekDataType();
        _lastParamArrayType = thread->PeekArrayType();

        if (!_paramWasString())
        {
            TrySuspendScript(
                thread, false, "Input argument %s expected to be string, got %s", GetPeekedParamInfo().c_str(),
                ToKindStr(_lastParamType, _lastParamArrayType)
            );
            _lastParamType      = DT_INVALID; // mark error
            _lastParamArrayType = eArrayType::AT_NONE;
            return nullptr;
        }

        // returns pointer to source data whenever possible
        const bool isVariableInt = IsVariable(_lastParamType) && (_lastParamArrayType == eArrayType::AT_NONE ||
                                                                  _lastParamArrayType == eArrayType::AT_INT);

        const bool isPointerArg = IsImmInteger(_lastParamType) || isVariableInt;

        // keep value for error message
        DWORD pointerValue = isPointerArg ? CLEO_PeekIntOpcodeParam(thread) : 0;

        auto str = CLEO_ReadStringPointerOpcodeParam(thread, buffer, bufferSize);

        if (str == nullptr) // reading string failed
        {
            if (isPointerArg && pointerValue <= MinValidAddress)
            {
                TrySuspendScript(
                    thread, false, "Invalid '0x%X' pointer of input string argument %s", pointerValue,
                    GetParamInfo().c_str()
                );
            }
            else
            {
                // other error
                TrySuspendScript(thread, false, "Invalid input argument %s", GetParamInfo().c_str());
            }

            _lastParamType      = DT_INVALID; // mark error
            _lastParamArrayType = eArrayType::AT_NONE;
            return nullptr;
        }

        return str;
    }

    static bool _writeParamText(CLEO::CRunningScript* thread, const StringParamBufferInfo& target, const char* str)
    {
        if (str != nullptr && (size_t)str <= MinValidAddress)
        {
            TrySuspendScript(
                thread, false, "Invalid '0x%X' source pointer of output string argument %s", str, target.paramInfo
            );
            return false;
        }

        if ((size_t)target.data <= MinValidAddress)
        {
            TrySuspendScript(
                thread, false, "Invalid '0x%X' target pointer of output string argument %s", target.data,
                target.paramInfo
            );
            return false;
        }

        if (target.size == 0)
        {
            return true; // done
        }

        bool addTerminator = target.needTerminator;
        size_t buffLen     = target.size - addTerminator;
        size_t length      = str == nullptr ? 0 : strlen(str);

        if (buffLen > length) addTerminator = true; // there is space left for terminator

        length = std::min<size_t>(length, buffLen);
        if (length > 0) std::memcpy(target.data, str, length);
        if (addTerminator) target.data[length] = '\0';

        return true;
    }

    static bool _writeParamText(CRunningScript* thread, const char* str)
    {
        _lastParamType      = thread->PeekDataType();
        _lastParamArrayType = thread->PeekArrayType();

        if (str != nullptr && (size_t)str <= MinValidAddress)
        {
            TrySuspendScript(
                thread, false, "Invalid '0x%X' source pointer of output string argument %s in script %s", str,
                GetPeekedParamInfo().c_str(), ScriptInfoStr(thread).c_str()
            );
            return false;
        }

        if (!_paramWasString(true))
        {
            TrySuspendScript(
                thread, false, "Output argument %s expected to be variable string, got %s in script %s",
                GetPeekedParamInfo().c_str(), ToKindStr(_lastParamType, _lastParamArrayType),
                ScriptInfoStr(thread).c_str()
            );
            return false;
        }

        if (IsImmInteger(_lastParamType) || IsVariable(_lastParamType)) // pointer to buffer
        {
            auto ptr = CLEO_PeekIntOpcodeParam(thread);

            if ((size_t)ptr <= MinValidAddress)
            {
                TrySuspendScript(
                    thread, false, "Invalid '0x%X' pointer of output string argument %s in script %s", ptr,
                    GetPeekedParamInfo().c_str(), ScriptInfoStr(thread).c_str()
                );
                return false;
            }
        }

        return _writeParamText(thread, _readParamStringInfo(thread), str); // done
    }

// Ignore X params.
#define OPCODE_SKIP_PARAMS(_count) CLEO::CLEO_SkipOpcodeParams(thread, _count)
// Ignore remaining variable arguments, including varArg terminator.
#define OPCODE_SKIP_VARARG_PARAMS() CLEO::CLEO_SkipUnusedVarArgs(thread)

// Get param type without advancing the script.
#define OPCODE_PEEK_PARAM_TYPE() thread->PeekDataType()
// Get count of remaining variable arguments (not including varArg terminator).
#define OPCODE_PEEK_VARARG_COUNT() CLEO::CLEO_GetVarArgCount(thread)

    // reading opcode input params. TODO: add range checks for limited size types?

// Read bool value.
#define OPCODE_READ_PARAM_BOOL()                                                                                       \
    CLEO::_readParam(thread).dwParam != false;                                                                         \
    if (!CLEO::_paramWasInt())                                                                                         \
    {                                                                                                                  \
        SUSPEND_INPUT_TYPE("integer")                                                                                  \
    }

// Read signed 8-bit integer.
#define OPCODE_READ_PARAM_INT8()                                                                                       \
    CLEO::_readParam(thread).cParam;                                                                                   \
    if (!CLEO::_paramWasInt())                                                                                         \
    {                                                                                                                  \
        SUSPEND_INPUT_TYPE("integer")                                                                                  \
    }

// Read unsigned 8-bit integer.
#define OPCODE_READ_PARAM_UINT8()                                                                                      \
    CLEO::_readParam(thread).ucParam;                                                                                  \
    if (!CLEO::_paramWasInt())                                                                                         \
    {                                                                                                                  \
        SUSPEND_INPUT_TYPE("integer")                                                                                  \
    }

// Read signed 16-bit integer.
#define OPCODE_READ_PARAM_INT16()                                                                                      \
    CLEO::_readParam(thread).wParam;                                                                                   \
    if (!CLEO::_paramWasInt())                                                                                         \
    {                                                                                                                  \
        SUSPEND_INPUT_TYPE("integer")                                                                                  \
    }

// Read unsigned 16-bit integer.
#define OPCODE_READ_PARAM_UINT16()                                                                                     \
    CLEO::_readParam(thread).usParam;                                                                                  \
    if (!CLEO::_paramWasInt())                                                                                         \
    {                                                                                                                  \
        SUSPEND_INPUT_TYPE("integer")                                                                                  \
    }

// Read signed 32-bit integer.
#define OPCODE_READ_PARAM_INT()                                                                                        \
    CLEO::_readParam(thread).nParam;                                                                                   \
    if (!CLEO::_paramWasInt())                                                                                         \
    {                                                                                                                  \
        SUSPEND_INPUT_TYPE("integer")                                                                                  \
    }

// Read unsigned 32-bit integer.
#define OPCODE_READ_PARAM_UINT()                                                                                       \
    CLEO::_readParam(thread).dwParam;                                                                                  \
    if (!CLEO::_paramWasInt())                                                                                         \
    {                                                                                                                  \
        SUSPEND_INPUT_TYPE("integer")                                                                                  \
    }

// Read float value.
#define OPCODE_READ_PARAM_FLOAT()                                                                                      \
    CLEO::_readParamFloat(thread).fParam;                                                                              \
    if (!CLEO::_paramWasFloat())                                                                                       \
    {                                                                                                                  \
        SUSPEND_COMPAT(                                                                                                \
            "Input argument %s expected to be float, got %s", CLEO::GetParamInfo().c_str(),                            \
            CLEO::ToKindStr(CLEO::_lastParamType, CLEO::_lastParamArrayType)                                           \
        );                                                                                                             \
    }

// Get raw data of any simple-type value (practically integers and floats).
#define OPCODE_READ_PARAM_ANY32()                                                                                      \
    CLEO::_readParam(thread);                                                                                          \
    if (!CLEO::_paramWasInt() && !CLEO::_paramWasFloat())                                                              \
    {                                                                                                                  \
        SUSPEND_INPUT_TYPE("int or float")                                                                             \
    }

// Reads param and creates const char* variable named 'varName' with pointer to null-terminated string.
#define OPCODE_READ_PARAM_STRING(_varName)                                                                             \
    char _buff_##_varName[CLEO::MAX_STR_LEN + 1];                                                                      \
    const char*##_varName = CLEO::_readParamText(thread, _buff_##_varName, CLEO::MAX_STR_LEN + 1);                     \
    if (!CLEO::_paramWasString())                                                                                      \
    {                                                                                                                  \
        return CLEO::OpcodeResult::OR_INTERRUPT;                                                                       \
    }

// Same as above, but text length is clamped to maxLength.
#define OPCODE_READ_PARAM_STRING_LEN(_varName, _maxLen)                                                                \
    char _buff_##_varName[_maxLen + 1];                                                                                \
    const char*##_varName = CLEO::_readParamText(thread, _buff_##_varName, _maxLen + 1);                               \
    if (##_varName != nullptr) ##_varName = _buff_##_varName;                                                          \
    if (!CLEO::_paramWasString())                                                                                      \
    {                                                                                                                  \
        return CLEO::OpcodeResult::OR_INTERRUPT;                                                                       \
    }

// Reads "format" string argument, then all var-args. Creates variable named 'varName' containing formatted
// text. Creates 'varNameOk' variable with pointer to the text, or nullptr if user provided invalid arguments.
#define OPCODE_READ_PARAM_STRING_FORMATTED(_varName)                                                                   \
    char _buff_format_##_varName[CLEO::MAX_STR_LEN + 1];                                                               \
    const char* _format_##_varName = CLEO::_readParamText(thread, _buff_format_##_varName, CLEO::MAX_STR_LEN + 1);     \
    if (!CLEO::_paramWasString())                                                                                      \
    {                                                                                                                  \
        return CLEO::OpcodeResult::OR_INTERRUPT;                                                                       \
    }                                                                                                                  \
    char _varName[2 * CLEO::MAX_STR_LEN + 1];                                                                          \
    char* _varName##Ok = CLEO::CLEO_ReadParamsFormatted(thread, _buff_format_##_varName, _varName, sizeof(_varName));  \
    if (_varName##Ok == nullptr)                                                                                       \
    {                                                                                                                  \
        SUSPEND("Invalid formatted string");                                                                           \
    }

// Reads all var-args and tries to put them into formatted string. Creates variable named 'varName' containing
// formatted text. Creates 'varNameOk' variable with pointer to the text, or nullptr if user provided invalid
// arguments.
#define OPCODE_READ_PARAMS_FORMATTED(_format, _varName)                                                                \
    char _varName[2 * CLEO::MAX_STR_LEN + 1];                                                                          \
    char* _varName##Ok = CLEO::CLEO_ReadParamsFormatted(thread, _format, _varName, sizeof(_varName));                  \
    if (_varName##Ok == nullptr)                                                                                       \
    {                                                                                                                  \
        SUSPEND("Invalid formatted string");                                                                           \
    }

// Reads param and creates const char* variable named 'varName' with pointer to resolved, null-terminated,
// filepath.
#define OPCODE_READ_PARAM_FILEPATH(_varName)                                                                           \
    char _buff_##_varName[512];                                                                                        \
    const char*##_varName = CLEO::_readParamText(thread, _buff_##_varName, 512);                                       \
    if (##_varName != nullptr) ##_varName = _buff_##_varName;                                                          \
    if (CLEO::_paramWasString())                                                                                       \
        CLEO::CLEO_ResolvePath(thread, _buff_##_varName, 512);                                                         \
    else                                                                                                               \
        return CLEO::OpcodeResult::OR_INTERRUPT;                                                                       \
    if (!CLEO::FilepathIsSafe(thread, ##_varName))                                                                     \
    {                                                                                                                  \
        SUSPEND("Forbidden file path '%s' outside game directories", ##_varName);                                      \
    }

// Read and validate memory address argument.
#define OPCODE_READ_PARAM_PTR()                                                                                        \
    CLEO::_readParam(thread).pParam;                                                                                   \
    if (!CLEO::_paramWasInt())                                                                                         \
    {                                                                                                                  \
        SUSPEND_INPUT_TYPE("integer");                                                                                 \
    }                                                                                                                  \
    else if (CLEO::_paramsArray[0].dwParam <= CLEO::MinValidAddress)                                                   \
    {                                                                                                                  \
        SUSPEND(                                                                                                       \
            "Invalid pointer '0x%X' input argument %s", CLEO::_paramsArray[0].dwParam, CLEO::GetParamInfo().c_str()    \
        );                                                                                                             \
    }

// Read and validate player id.
#define OPCODE_READ_PARAM_PLAYER_ID()                                                                                  \
    CLEO::_readParam(thread).dwParam;                                                                                  \
    if (!CLEO::_paramWasInt())                                                                                         \
    {                                                                                                                  \
        SUSPEND_INPUT_TYPE("integer");                                                                                 \
    }                                                                                                                  \
    else if (!CLEO::IsPlayerIdValid(CLEO::_paramsArray[0].dwParam))                                                    \
    {                                                                                                                  \
        SUSPEND(                                                                                                       \
            "Invalid player id '0x%X' input argument %s", CLEO::_paramsArray[0].dwParam, CLEO::GetParamInfo().c_str()  \
        );                                                                                                             \
    }

// For opcodes with mixed params order, where 'store_to' occurs before input arguments.
//
// Get pointer to simple-type variable param to write result later.
#define OPCODE_READ_PARAM_OUTPUT_VAR_ANY32()                                                                           \
    CLEO::_readParamVariable(thread);                                                                                  \
    if (!CLEO::_paramWasVariable()) SUSPEND_OUTPUT_TYPE("int or float")

// Get pointer to integer variable param to write result later.
#define OPCODE_READ_PARAM_OUTPUT_VAR_INT()                                                                             \
    (int*)CLEO::_readParamVariable(thread);                                                                            \
    if (!CLEO::_paramWasVariable()) SUSPEND_OUTPUT_TYPE("int")                                                         \
    if (!CLEO::_paramWasInt(true)) SUSPEND_OUTPUT_TYPE("int")

// Get pointer to float variable param to write result later.
#define OPCODE_READ_PARAM_OUTPUT_VAR_FLOAT()                                                                           \
    (float*)CLEO::_readParamVariable(thread);                                                                          \
    if (!CLEO::_paramWasVariable()) SUSPEND_OUTPUT_TYPE("float")                                                       \
    if (!CLEO::_paramWasFloat(true))                                                                                   \
    {                                                                                                                  \
        SUSPEND_COMPAT(                                                                                                \
            "Output argument %s expected to be variable float, got %s", CLEO::GetParamInfo().c_str(),                  \
            CLEO::ToKindStr(CLEO::_lastParamType, CLEO::_lastParamArrayType)                                           \
        );                                                                                                             \
    }

// Returns instance of StringParamBufferInfo used to write string param later.
#define OPCODE_READ_PARAM_OUTPUT_VAR_STRING()                                                                          \
    CLEO::_readParamStringInfo(thread);                                                                                \
    if (!CLEO::_paramWasString(true)) SUSPEND_OUTPUT_TYPE("string")

// Writing opcode output/result data.
//
// Write bool value.
#define OPCODE_WRITE_PARAM_BOOL(_value)                                                                                \
    CLEO::_writeParam(thread, _value);                                                                                 \
    if (!CLEO::_paramWasInt(true)) SUSPEND_OUTPUT_TYPE("int")

// Write signed 8-bit integer.
#define OPCODE_WRITE_PARAM_INT8(_value)                                                                                \
    CLEO::_writeParam(thread, _value);                                                                                 \
    if (!CLEO::_paramWasInt(true)) SUSPEND_OUTPUT_TYPE("int")

// Write unsigned 8-bit integer.
#define OPCODE_WRITE_PARAM_UINT8(_value)                                                                               \
    CLEO::_writeParam(thread, _value);                                                                                 \
    if (!CLEO::_paramWasInt(true)) SUSPEND_OUTPUT_TYPE("int")

// Write signed 16-bit integer.
#define OPCODE_WRITE_PARAM_INT16(_value)                                                                               \
    CLEO::_writeParam(thread, _value);                                                                                 \
    if (!CLEO::_paramWasInt(true)) SUSPEND_OUTPUT_TYPE("int")

// Write unsigned 16-bit integer.
#define OPCODE_WRITE_PARAM_UINT16(_value)                                                                              \
    CLEO::_writeParam(thread, _value);                                                                                 \
    if (!CLEO::_paramWasInt(true)) SUSPEND_OUTPUT_TYPE("int")

// Write signed 32-bit integer.
#define OPCODE_WRITE_PARAM_INT(_value)                                                                                 \
    CLEO::_writeParam(thread, _value);                                                                                 \
    if (!CLEO::_paramWasInt(true)) SUSPEND_OUTPUT_TYPE("int")

// Write unsigned 32-bit integer.
#define OPCODE_WRITE_PARAM_UINT(_value)                                                                                \
    CLEO::_writeParam(thread, _value);                                                                                 \
    if (!CLEO::_paramWasInt(true)) SUSPEND_OUTPUT_TYPE("int")

// Write raw data into simple-type variable (practically integers and floats).
#define OPCODE_WRITE_PARAM_ANY32(_value)                                                                               \
    CLEO::_writeParam(thread, _value);                                                                                 \
    if (!CLEO::_paramWasInt(true) && !CLEO::_paramWasFloat(true)) SUSPEND_OUTPUT_TYPE("int or float")

// Write float value.
#define OPCODE_WRITE_PARAM_FLOAT(_value)                                                                               \
    CLEO::_writeParam(thread, _value);                                                                                 \
    if (!CLEO::_paramWasFloat(true)) SUSPEND_OUTPUT_TYPE("float")

// Write string value.
#define OPCODE_WRITE_PARAM_STRING(_value)                                                                              \
    if (!CLEO::_writeParamText(thread, _value)) return CLEO::OpcodeResult::OR_INTERRUPT;

// Write param using info object received from OPCODE_READ_PARAM_OUTPUT_VAR_STRING.
#define OPCODE_WRITE_PARAM_VAR_STRING(_info, _value)                                                                   \
    if (!CLEO::_writeParamText(thread, _info, _value)) return CLEO::OpcodeResult::OR_INTERRUPT;

// Write memory address.
#define OPCODE_WRITE_PARAM_PTR(_value)                                                                                 \
    CLEO::_writeParamPtr(thread, (void*)_value);                                                                       \
    if (!CLEO::_paramWasInt(true)) SUSPEND_OUTPUT_TYPE("int")

} // namespace CLEO