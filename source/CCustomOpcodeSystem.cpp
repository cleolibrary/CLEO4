#include "stdafx.h"
#include "CleoBase.h"
#include "CGameVersionManager.h"
#include "CCustomOpcodeSystem.h"
#include "ScmFunction.h"

namespace CLEO
{
    CRunningScript* CCustomOpcodeSystem::lastScript = nullptr;
    WORD CCustomOpcodeSystem::lastOpcode            = 0xFFFF;
    WORD* CCustomOpcodeSystem::lastOpcodePtr        = nullptr;
    WORD CCustomOpcodeSystem::lastCustomOpcode      = 0;
    std::string CCustomOpcodeSystem::lastErrorMsg   = {};
    WORD CCustomOpcodeSystem::prevOpcode            = 0xFFFF;
    BYTE CCustomOpcodeSystem::handledParamCount     = 0;

    OpcodeResult CCustomOpcodeSystem::OnOpcodeFinished(CRunningScript* thread, OpcodeResult result)
    {
        // execute registered callbacks
        OpcodeResult callbackResult = OR_NONE;
        for (void* func : CleoInstance.GetCallbacks(eCallbackId::ScriptOpcodeProcessAfter))
        {
            typedef OpcodeResult WINAPI callback(CRunningScript*, DWORD, OpcodeResult);
            auto res       = ((callback*)func)(thread, CCustomOpcodeSystem::lastOpcode, result);
            callbackResult = std::max(res, callbackResult); // store result with highest value from all callbacks
        }
        thread->bIsProcessing = false; // opcode processing ended
        return (callbackResult != OR_NONE) ? callbackResult : result;
    }

    // opcode handler for custom opcodes
    OpcodeResult __fastcall CCustomOpcodeSystem::customOpcodeHandler(CRunningScript* thread, int dummy, WORD opcode)
    {
        prevOpcode        = (thread != lastScript) ? 0xFFFF : lastOpcode;
        lastScript        = thread;
        lastOpcode        = opcode;
        lastOpcodePtr     = (WORD*)thread->GetBytePointer() - 1; // rewind to the opcode start
        handledParamCount = 0;

        // check if last opcode ended correctly
        if (thread->bIsProcessing && !IsLegacyScript(thread))
        {
            auto result = TrySuspendScript(
                thread, true,
                "Unexpected opcode [%04X], likely caused by an error that was silently ignored (e.g. in SAMP)", opcode
            );
            return OnOpcodeFinished(thread, result);
        }

        thread->bIsProcessing = true; // opcode processing started

        // prevent past code execution
        if (thread->IsCustom() && !IsLegacyScript(thread))
        {
            auto cs     = (CCustomScript*)thread;
            auto endPos = cs->GetBasePointer() + cs->GetCodeSize();
            if ((BYTE*)lastOpcodePtr == endPos ||
                (BYTE*)lastOpcodePtr == (endPos - 1)) // consider script can end with incomplete opcode
            {
                auto result = TrySuspendScript(
                    thread, true,
                    "Code execution reached end of script. This may be caused by missing TERMINATE_THIS_SCRIPT"
                );
                return OnOpcodeFinished(thread, result);
            }
        }

        // execute registered callbacks
        for (void* func : CleoInstance.GetCallbacks(eCallbackId::ScriptOpcodeProcessBefore))
        {
            typedef OpcodeResult WINAPI callback(CRunningScript*, DWORD);

            if (auto result = ((callback*)func)(thread, opcode); result != OR_NONE)
            {
                return OnOpcodeFinished(thread, result); // command processed by callback, done
            }
        }

        if (opcode > Opcode_Max)
        {
            auto result = TrySuspendScript(thread, false, "Opcode [%04X] out of supported range!", opcode);
            return OnOpcodeFinished(thread, result);
        }

        CustomOpcodeHandler handler = customOpcodeProc[opcode];
        if (handler != nullptr)
        {
            lastCustomOpcode = opcode;
            return OnOpcodeFinished(thread, handler(thread));
        }

        // Not registered as custom opcode. Call game's original handler
        if (auto result = CallNativeOpcode(thread, opcode); result != OR_ERROR)
        {
            return OnOpcodeFinished(thread, result);
        }

        auto extensionMsg = CleoInstance.OpcodeInfoDb.GetExtensionMissingMessage(opcode);
        if (!extensionMsg.empty())
        {
            extensionMsg = " " + extensionMsg;
        }

        auto result = TrySuspendScript(thread, false, "Opcode [%04X] not found!%s", opcode, extensionMsg.c_str());
        return OnOpcodeFinished(thread, result);
    }

    void CCustomOpcodeSystem::Inject(CCodeInjector& inj)
    {
        TRACE("Injecting CustomOpcodeSystem...");
        CGameVersionManager& gvm = CleoInstance.VersionManager;

        // replace all handlers in original table
        // store original opcode handlers for later use
        auto handlersTable = (OpcodeHandler*)::CRunningScript::CommandHandlerTable;
        for (size_t i = 0; i < OriginalOpcodeHandlersCount; i++)
        {
            originalOpcodeHandlers[i] = handlersTable[i];
            handlersTable[i]          = (OpcodeHandler)customOpcodeHandler;
        }

        // initialize and apply new handlers table
        for (size_t i = 0; i < CustomOpcodeHandlersCount; i++)
        {
            customOpcodeHandlers[i] = (OpcodeHandler)customOpcodeHandler;
        }

        inj.MemoryWrite(gvm.TranslateMemoryAddress(MA_OPCODE_HANDLER_REF_1), &customOpcodeHandlers);
        inj.MemoryWrite(gvm.TranslateMemoryAddress(MA_OPCODE_HANDLER_REF_2), &customOpcodeHandlers);
    }

    void CCustomOpcodeSystem::Init()
    {
        if (initialized)
        {
            return;
        }

        TRACE(""); // separator
        TRACE("Initializing CLEO core opcodes...");

        CLEO_RegisterOpcode(0x004E, opcode_004E);
        CLEO_RegisterOpcode(0x0050, opcode_0050);
        CLEO_RegisterOpcode(0x0051, opcode_0051);
        CLEO_RegisterOpcode(0x0417, opcode_0417);
        CLEO_RegisterOpcode(0x0A92, opcode_0A92);
        CLEO_RegisterOpcode(0x0A93, opcode_0A93);
        CLEO_RegisterOpcode(0x0A94, opcode_0A94);
        CLEO_RegisterOpcode(0x0A95, opcode_0A95);
        CLEO_RegisterOpcode(0x0AA0, opcode_0AA0);
        CLEO_RegisterOpcode(0x0AA1, opcode_0AA1);
        CLEO_RegisterOpcode(0x0AA9, opcode_0AA9);
        CLEO_RegisterOpcode(0x0AB1, opcode_0AB1);
        CLEO_RegisterOpcode(0x0AB2, opcode_0AB2);
        CLEO_RegisterOpcode(0x0AB3, opcode_0AB3);
        CLEO_RegisterOpcode(0x0AB4, opcode_0AB4);

        CLEO_RegisterOpcode(0x0DD5, opcode_0DD5); // get_platform

        CLEO_RegisterOpcode(0x2000, opcode_2000); // get_cleo_arg_count
        // 2001 free
        CLEO_RegisterOpcode(0x2002, opcode_2002); // cleo_return_with
        CLEO_RegisterOpcode(0x2003, opcode_2003); // cleo_return_fail

        initialized = true;
    }

    void CCustomOpcodeSystem::GameEnd()
    {
        TRACE("Cleaning up script data...");

        CleoInstance.CallCallbacks(eCallbackId::ScriptsFinalize);

        // clean up after opcode_0AB1
        ScmFunction::Clear();
    }

    CCustomOpcodeSystem::~CCustomOpcodeSystem()
    {
        TRACE(""); // separator
        TRACE("Custom Opcode System finalized:");
        TRACE(" Last opcode executed: %04X", lastOpcode);
        TRACE(" Previous opcode executed: %04X", prevOpcode);
    }

    CCustomOpcodeSystem::OpcodeHandler CCustomOpcodeSystem::originalOpcodeHandlers[OriginalOpcodeHandlersCount];
    CCustomOpcodeSystem::OpcodeHandler CCustomOpcodeSystem::customOpcodeHandlers[CustomOpcodeHandlersCount];
    CustomOpcodeHandler CCustomOpcodeSystem::customOpcodeProc[Opcode_Max + 1];

    bool CCustomOpcodeSystem::IsOpcodeSupported(WORD opcode)
    {
        opcode &= 0x7FFF; // strip condition negation flag
        return customOpcodeProc[opcode] != nullptr || opcode <= Opcode_Max_Native;
    }

    bool CCustomOpcodeSystem::RegisterOpcode(WORD opcode, CustomOpcodeHandler callback)
    {
        if (opcode > Opcode_Max)
        {
            SHOW_ERROR("Can not register [%04X] opcode! Out of supported range.", opcode);
            return false;
        }

        CustomOpcodeHandler& dst = customOpcodeProc[opcode];
        if (*dst != nullptr)
        {
            LOG_WARNING(0, "Opcode [%04X] already registered! Replacing...", opcode);
        }

        dst = callback;
        TRACE("Opcode [%04X] registered", opcode);
        return true;
    }

    OpcodeResult _CallNativeOpcode(CRunningScript* thread, void* handler, DWORD opcode)
    {
        // wrapped in separate function as otherwise some problems occur in
        // debug builds
        OpcodeResult result;
        _asm
        {
			push opcode
			mov ecx, thread
			call handler
			mov result, al
        }
        return result;
    }

    OpcodeResult CCustomOpcodeSystem::CallNativeOpcode(CRunningScript* thread, WORD opcode)
    {
        if (opcode > Opcode_Max_Native)
        {
            return OR_ERROR;
        }

        size_t tableIdx = opcode / Opcode_Table_Size;
        return _CallNativeOpcode(thread, originalOpcodeHandlers[tableIdx], opcode);
    }

    const char* ReadStringParam(CRunningScript* thread, char* buff, int buffSize)
    {
        if (buffSize > 0)
        {
            buff[buffSize - 1] = '\0'; // buffer always terminated
        }
        return GetScriptStringParam(thread, 0, buff, buffSize - 1); // minus terminator
    }

    // write output\result string parameter
    bool WriteStringParam(CRunningScript* thread, const char* str)
    {
        auto target = GetStringParamWriteBuffer(thread);
        return WriteStringParam(target, str);
    }

    bool WriteStringParam(const StringParamBufferInfo& target, const char* str)
    {
        CCustomOpcodeSystem::lastErrorMsg.clear();

        if (str != nullptr && (size_t)str <= MinValidAddress)
        {
            CCustomOpcodeSystem::lastErrorMsg = StringPrintf("Writing string from invalid '0x%X' pointer", target.data);
            return false;
        }

        if ((size_t)target.data <= MinValidAddress)
        {
            CCustomOpcodeSystem::lastErrorMsg =
                StringPrintf("Writing string into invalid '0x%X' pointer argument", target.data);
            return false;
        }

        if (target.size == 0)
        {
            return false;
        }

        bool addTerminator = target.needTerminator;
        size_t buffLen     = target.size - addTerminator;
        size_t length      = str == nullptr ? 0 : strlen(str);

        if (buffLen > length)
        {
            addTerminator = true; // there is space left for terminator
        }

        length = std::min(length, buffLen);
        if (length > 0)
        {
            std::memcpy(target.data, str, length);
        }
        if (addTerminator)
        {
            target.data[length] = '\0';
        }

        return true;
    }

    StringParamBufferInfo GetStringParamWriteBuffer(CRunningScript* thread)
    {
        StringParamBufferInfo result;
        CCustomOpcodeSystem::lastErrorMsg.clear();

        auto paramType = thread->PeekDataType();
        if (IsImmInteger(paramType) || IsVariable(paramType))
        {
            // address to output buffer
            CScriptEngine::GetScriptParams(thread, 1);

            if (opcodeParams[0].dwParam <= MinValidAddress)
            {
                CCustomOpcodeSystem::lastErrorMsg =
                    StringPrintf("Writing string into invalid '0x%X' pointer argument", opcodeParams[0].dwParam);
                return result; // error
            }

            result.data           = opcodeParams[0].pcParam;
            result.size           = 0x7FFFFFFF; // user allocated memory block can be any size
            result.needTerminator = true;

            return result;
        }
        else if (IsVarString(paramType))
        {
            switch (paramType)
            {
            // short string variable
            case DT_VAR_TEXTLABEL:
            case DT_LVAR_TEXTLABEL:
            case DT_VAR_TEXTLABEL_ARRAY:
            case DT_LVAR_TEXTLABEL_ARRAY:
                result.data           = (char*)CScriptEngine::GetScriptParamPointer(thread);
                result.size           = 8;
                result.needTerminator = false;
                return result;

            // long string variable
            case DT_VAR_STRING:
            case DT_LVAR_STRING:
            case DT_VAR_STRING_ARRAY:
            case DT_LVAR_STRING_ARRAY:
                result.data           = (char*)CScriptEngine::GetScriptParamPointer(thread);
                result.size           = 16;
                result.needTerminator = false;
                return result;
            }
        }

        CCustomOpcodeSystem::lastErrorMsg = StringPrintf("Writing string, got argument %s", ToKindStr(paramType));
        CLEO_SkipOpcodeParams(thread, 1); // skip unhandled param
        return result;                    // error
    }

    // perform 'sprintf'-operation for parameters, passed through SCM
    char* ReadFormattedString(CRunningScript* thread, const char* format, char* outputStr, DWORD len)
    {
        if (format == nullptr)
        {
            LOG_WARNING(thread, "Format string is nullptr in script %s", ScriptInfoStr(thread).c_str());
            SkipUnusedVarArgs(thread); // skip terminator too
            return nullptr;            // error
        }

        unsigned int written = 0;
        const char* iter     = format;
        char* outIter        = outputStr;
        char bufa[MAX_STR_LEN + 1], fmtbufa[64], *fmta;

        while (*iter)
        {
            while (*iter && *iter != '%')
            {
                if (written++ >= len)
                {
                    goto _ReadFormattedString_OutOfMemory;
                }
                *outIter++ = *iter++;
            }

            if (*iter == '%')
            {
                // end of format string
                if (iter[1] == '\0')
                {
                    LOG_WARNING(thread, "Incomplete format specifier in script %s", ScriptInfoStr(thread).c_str());
                    SkipUnusedVarArgs(thread);
                    return nullptr; // error
                }

                // escaped % character
                if (iter[1] == '%')
                {
                    if (written++ >= len)
                    {
                        goto _ReadFormattedString_OutOfMemory;
                    }
                    *outIter++ = '%';
                    iter += 2;
                    continue;
                }

                // get flags and width specifier
                fmta    = fmtbufa;
                *fmta++ = *iter++;
                while (*iter == '0' || *iter == '+' || *iter == '-' || *iter == ' ' || *iter == '*' || *iter == '#')
                {
                    if (*iter == '*')
                    {
                        // get width
                        if (thread->PeekDataType() == DT_END)
                        {
                            goto _ReadFormattedString_ArgMissing;
                        }
                        CScriptEngine::GetScriptParams(thread, 1);
                        _itoa_s(opcodeParams[0].dwParam, bufa, 10);

                        char* buffiter = bufa;
                        while (*buffiter)
                        {
                            *fmta++ = *buffiter++;
                        }
                    }
                    else
                    {
                        *fmta++ = *iter;
                    }
                    iter++;
                }

                // get immediate width value
                while (isdigit(*iter))
                {
                    *fmta++ = *iter++;
                }

                // get precision
                if (*iter == '.')
                {
                    *fmta++ = *iter++;
                    if (*iter == '*')
                    {
                        if (thread->PeekDataType() == DT_END)
                        {
                            goto _ReadFormattedString_ArgMissing;
                        }
                        CScriptEngine::GetScriptParams(thread, 1);
                        _itoa_s(opcodeParams[0].dwParam, bufa, 10);

                        char* buffiter = bufa;
                        while (*buffiter)
                        {
                            *fmta++ = *buffiter++;
                        }
                    }
                    else
                    {
                        while (isdigit(*iter))
                        {
                            *fmta++ = *iter++;
                        }
                    }
                }
                // get size
                if (*iter == 'h')
                {
                    // handle h (short)
                    *fmta++ = *iter++;
                    if (*iter == 'h')
                    {
                        // handle hh (signed char)
                        *fmta++ = *iter++;
                    }
                }
                else if (*iter == 'l')
                {
                    // handle l (long)
                    *fmta++ = *iter++;
                }

                // check if argument is available
                switch (tolower(*iter))
                {
                case 's':
                case 'c':
                case 'p':
                case 'd':
                case 'i':
                case 'o':
                case 'u':
                case 'x':
                case 'a':
                case 'e':
                case 'f':
                case 'g': {
                    if (thread->PeekDataType() == DT_END)
                    {
                    _ReadFormattedString_ArgMissing: // jump here on error
                        LOG_WARNING(
                            thread, "Too many format specifiers in format string in script %s",
                            ScriptInfoStr(thread).c_str()
                        );
                        thread->IncPtr(); // skip vararg terminator
                        outputStr[written] = '\0';
                        return nullptr; // error
                    }
                }
                }

                switch (*iter)
                {
                case 'S':
                case 's':
                    if (ReadStringParam(thread, bufa, sizeof(bufa)) == nullptr)
                    {
                        strcpy_s(bufa, "(INVALID_STR)");
                    }
                    break;

                case 'C':
                case 'c':
                    CScriptEngine::GetScriptParams(thread, 1);
                    bufa[0] = (char)opcodeParams[0].nParam;
                    bufa[1] = '\0';
                    break;

                case 'p':
                    CScriptEngine::GetScriptParams(thread, 1);
                    sprintf_s(bufa, "%08x", opcodeParams[0].dwParam);
                    break;
                case 'P':
                    CScriptEngine::GetScriptParams(thread, 1);
                    sprintf_s(bufa, "%08X", opcodeParams[0].dwParam);
                    break;
                case 'a':
                case 'A':
                case 'e':
                case 'E':
                case 'f':
                case 'F':
                case 'g':
                case 'G':
                    *fmta++ = *iter;
                    *fmta   = '\0';
                    CScriptEngine::GetScriptParams(thread, 1);
                    sprintf_s(bufa, fmtbufa, opcodeParams[0].fParam);
                    break;

                case 'd':
                case 'D':
                case 'i':
                case 'I':
                case 'o':
                case 'O':
                case 'u':
                case 'U':
                    *fmta++ = (char)tolower(*iter); // normalize to lowercase
                    *fmta   = '\0';
                    CScriptEngine::GetScriptParams(thread, 1);
                    sprintf_s(bufa, fmtbufa, opcodeParams[0].dwParam);
                    break;
                case 'x':
                case 'X':
                    *fmta++ = *iter;
                    *fmta   = '\0';
                    CScriptEngine::GetScriptParams(thread, 1);
                    sprintf_s(bufa, fmtbufa, opcodeParams[0].dwParam);
                    break;
                default:
                    // unrecognized or incomplete specifier - error
                    *fmta++ = *iter;
                    *fmta   = '\0';
                    LOG_WARNING(
                        thread, "Unknown format specifier '%s' in script %s", fmtbufa, ScriptInfoStr(thread).c_str()
                    );
                    SkipUnusedVarArgs(thread);
                    outputStr[written] = '\0';
                    return nullptr; // error
                }

                char* bufaiter = bufa;
                while (*bufaiter)
                {
                    if (written++ >= len)
                    {
                        goto _ReadFormattedString_OutOfMemory;
                    }
                    *outIter++ = *bufaiter++;
                }
                iter++;
            }
        }

        if (written >= len)
        {
        _ReadFormattedString_OutOfMemory: // jump here on error

            LOG_WARNING(
                thread, "Target buffer too small (%d) to read whole formatted string in script %s", len,
                ScriptInfoStr(thread).c_str()
            );
            SkipUnusedVarArgs(thread);
            outputStr[len - 1] = '\0';
            return nullptr; // error
        }

        // still more var-args available
        if (thread->PeekDataType() != DT_END)
        {
            LOG_WARNING(thread, "Too many arguments for format string in script %s", ScriptInfoStr(thread).c_str());
        }
        SkipUnusedVarArgs(thread); // skip terminator too

        outputStr[written] = '\0';
        return outputStr;
    }

    OpcodeResult CCustomOpcodeSystem::CleoReturnGeneric(
        WORD opcode, CRunningScript* thread, bool returnArgs, DWORD returnArgCount, bool strictArgCount
    )
    {
        auto cs = reinterpret_cast<CCustomScript*>(thread);

        ScmFunction* scmFunc = ScmFunction::Get(cs->GetScmFunction());
        if (scmFunc == nullptr)
        {
            SUSPEND("Invalid Cleo Call reference. [%04X] possibly used without preceding [0AB1]", opcode);
        }

        // store return arguments
        static SCRIPT_VAR arguments[32];
        static bool argumentIsStr[32];
        std::forward_list<std::string> stringParams; // scope guard for strings
        auto callIP = scmFunc->callIP;               // store call ip for error messages

        if (returnArgs)
        {
            if (returnArgCount > 32)
            {
                SUSPEND("Opcode [%04X] has too many (%d) args", opcode, returnArgCount);
            }

            auto nVarArg = GetVarArgCount(thread);
            if (returnArgCount > nVarArg)
            {
                SUSPEND("Opcode [%04X] declared %d args, but %d was provided", opcode, returnArgCount, nVarArg);
            }

            for (DWORD i = 0; i < returnArgCount; i++)
            {
                SCRIPT_VAR* arg  = arguments + i;
                argumentIsStr[i] = false;

                auto paramType = (eDataType)*thread->GetBytePointer();
                if (IsImmInteger(paramType) || IsVariable(paramType))
                {
                    arg->dwParam = CLEO_GetIntOpcodeParam(thread);
                }
                else if (paramType == DT_FLOAT)
                {
                    arg->fParam = CLEO_GetFloatOpcodeParam(thread);
                }
                else if (IsImmString(paramType) || IsVarString(paramType))
                {
                    argumentIsStr[i] = true;

                    OPCODE_READ_PARAM_STRING(str);
                    stringParams.emplace_front(str);
                    arg->pcParam = stringParams.front().data();
                }
                else
                {
                    SUSPEND("Invalid argument type '0x%02X' in opcode [%04X]", paramType, opcode);
                }
            }
        }

        // handle program flow
        scmFunc->Return(cs); // jump back to cleo_call, right after last input
                             // param. Return slot var args starts here
        delete scmFunc;

        if (returnArgs)
        {
            DWORD returnSlotCount = GetVarArgCount(cs);
            if (returnSlotCount != returnArgCount)
            {
                if (strictArgCount)
                {
                    SUSPEND_COMPAT(
                        "Opcode [%04X] returned %d params, while function caller expected %d", opcode, returnArgCount,
                        returnSlotCount
                    );
                }
                else
                {
                    LOG_WARNING(
                        thread, "Opcode [%04X] returned %d params, while function caller expected %d in script %s",
                        opcode, returnArgCount, returnSlotCount, cs->GetInfoStr().c_str()
                    );
                }
            }

            // set return args
            for (DWORD i = 0; i < std::min<DWORD>(returnArgCount, returnSlotCount); i++)
            {
                auto arg = (SCRIPT_VAR*)thread->GetBytePointer();

                auto paramType = *(eDataType*)arg;
                if (IsVarString(paramType))
                {
                    OPCODE_WRITE_PARAM_STRING(arguments[i].pcParam);
                }
                else if (IsVariable(paramType))
                {
                    if (argumentIsStr[i]) // source was string, write it into
                                          // provided buffer ptr
                    {
                        OPCODE_WRITE_PARAM_STRING(arguments[i].pcParam);
                    }
                    else
                    {
                        CLEO_SetIntOpcodeParam(thread, arguments[i].dwParam);
                    }
                }
                else
                {
                    // We iterate output params in 0AB1 now.
                    lastOpcodePtr = (WORD*)callIP;
                    prevOpcode    = opcode;
                    lastOpcode    = 0x0AB1;
                    SUSPEND(
                        "Expected a variable to store the returned value, found %s in opcode [%04X]", ToStr(paramType),
                        0x0AB1
                    );
                }
            }
        }

        SkipUnusedVarArgs(thread); // skip var args terminator too

        return OR_CONTINUE;
    }

    void SkipUnusedVarArgs(CRunningScript* thread)
    {
        while (thread->PeekDataType() != DT_END)
        {
            CLEO_SkipOpcodeParams(thread, 1);
        }

        thread->IncPtr(); // skip terminator
    }

    DWORD GetVarArgCount(CRunningScript* thread)
    {
        // store state
        const auto ip            = thread->GetBytePointer();
        const auto handledParams = CleoInstance.OpcodeSystem.handledParamCount;

        DWORD count = 0;
        while (thread->PeekDataType() != DT_END)
        {
            CLEO_SkipOpcodeParams(thread, 1);
            count++;
        }

        // restore state
        thread->SetIp(ip);
        CleoInstance.OpcodeSystem.handledParamCount = handledParams;

        return count;
    }

    /************************************************************************/
    /*						Opcode definitions								*/
    /************************************************************************/

    // terminate_this_script
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_004E(CRunningScript* thread)
    {
        CleoInstance.ScriptEngine.RemoveScript(thread);
        return OR_INTERRUPT;
    }

    // gosub
    // gosub [label]
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0050(CRunningScript* thread)
    {
        constexpr auto Stack_Size = _countof(CRunningScript::Stack);
        if (thread->SP >= Stack_Size)
        {
            SUSPEND("Call stack overflow\nMax up to %d nested gosub calls is supported", Stack_Size);
        }

        return CallNativeOpcode(thread, 0x0050); // call game's original
    }

    // GOSUB return
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0051(CRunningScript* thread)
    {
        if (thread->SP == 0 && !IsLegacyScript(thread)) // CLEO5 - allow use of GOSUB `return` to exit cleo calls too
        {
            OPCODE_CONDITION_RESULT(false);
            return CleoInstance.OpcodeSystem.CleoReturnGeneric(0x0051, thread, false); // try CLEO's function return
        }

        if (thread->SP == 0)
        {
            SUSPEND("`return` used without preceding `gosub` call");
        }

        return CallNativeOpcode(thread, 0x0051); // call game's original
    }

    // load_and_launch_mission_internal
    // load_and_launch_mission_internal {index} [int]
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0417(CRunningScript* thread)
    {
        CleoInstance.ScriptEngine.missionIndex = CLEO_PeekIntOpcodeParam(thread);

        return CallNativeOpcode(thread, 0x0417); // call game's original
    }

    // stream_custom_script
    // stream_custom_script {scriptFileName} [string] [arguments]
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0A92(CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(path);

        // convert path from relative to CLEO directory to relative to game directory
        auto filename = reinterpret_cast<CCustomScript*>(thread)->ResolvePath(path, DIR_CLEO);

        TRACE(
            "[0A92] Starting new custom script %s from thread named '%s'", filename.c_str(), thread->GetName().c_str()
        );

        auto cs = new CCustomScript(filename.c_str(), false, thread);
        thread->SetConditionResult(cs && cs->IsOk());
        if (cs && cs->IsOk())
        {
            CleoInstance.ScriptEngine.AddCustomScript(cs);
            ((::CRunningScript*)thread)->ReadParametersForNewlyStartedScript((::CRunningScript*)cs);
        }
        else
        {
            if (cs)
            {
                delete cs;
            }
            SkipUnusedVarArgs(thread);
            LOG_WARNING(0, "Failed to load script '%s' in script %s", filename.c_str(), ScriptInfoStr(thread).c_str());
        }

        return OR_CONTINUE;
    }

    // terminate_this_custom_script
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0A93(CRunningScript* thread)
    {
        CCustomScript* cs = reinterpret_cast<CCustomScript*>(thread);
        if (thread->IsMission() || !cs->IsCustom())
        {
            LOG_WARNING(
                0,
                "Incorrect usage of opcode [0A93] in script '%s'. Use [004E] "
                "instead.",
                ScriptInfoStr(thread).c_str()
            );
            return OR_CONTINUE; // legacy behavior
        }

        CleoInstance.ScriptEngine.RemoveScript(thread);
        return OR_INTERRUPT;
    }

    // load_and_launch_custom_mission
    // load_and_launch_custom_mission {scriptFileName} [string] [arguments]
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0A94(CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(path);

        // convert path from relative to CLEO directory to relative to game directory
        auto filename = reinterpret_cast<CCustomScript*>(thread)->ResolvePath(path, DIR_CLEO);

        filename += ".cm"; // add custom mission extension
        TRACE(
            "[0A94] Starting new custom mission '%s' from thread named '%s'", filename.c_str(),
            thread->GetName().c_str()
        );

        auto cs = new CCustomScript(filename.c_str(), true, thread);
        thread->SetConditionResult(cs && cs->IsOk());
        if (cs && cs->IsOk())
        {
            CleoInstance.ScriptEngine.AddCustomScript(cs);
            CTheScripts::WipeLocalVariableMemoryForMissionScript();
            auto fakeScriptAddress =
                (BYTE*)missionLocals - offsetof(CRunningScript, LocalVar); // TODO: maybe copy params ourself instead?
            ((::CRunningScript*)thread)->ReadParametersForNewlyStartedScript((::CRunningScript*)fakeScriptAddress);
        }
        else
        {
            if (cs)
            {
                delete cs;
            }
            SkipUnusedVarArgs(thread);
            LOG_WARNING(
                0, "[0A94] Failed to load mission '%s' from script '%s'.", filename.c_str(), thread->GetName().c_str()
            );
        }

        return OR_CONTINUE;
    }

    // save_this_custom_script
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0A95(CRunningScript* thread)
    {
        if (thread->IsCustom())
        {
            reinterpret_cast<CCustomScript*>(thread)->EnableSaving();
        }
        return OR_CONTINUE;
    }

    // gosub_if_false
    // gosub_if_false [label]
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0AA0(CRunningScript* thread)
    {
        auto offset = OPCODE_READ_PARAM_INT();

        if (thread->GetConditionResult())
        {
            return OR_CONTINUE;
        }

        constexpr auto Stack_Size = _countof(CRunningScript::Stack);
        if (thread->SP >= Stack_Size)
        {
            SUSPEND("Call stack overflow\nMax up to %d nested gosub calls is supported", Stack_Size);
        }

        thread->PushStack(thread->GetBytePointer());
        thread->Jump(offset);
        return OR_CONTINUE;
    }

    // return_if_false
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0AA1(CRunningScript* thread)
    {
        if (thread->GetConditionResult())
        {
            return OR_CONTINUE;
        }

        if (thread->SP == 0)
        {
            SUSPEND("`return_if_false` used without preceding `gosub` call");
        }

        thread->SetIp(thread->PopStack());
        return OR_CONTINUE;
    }

    // is_game_version_original
    // is_game_version_original (logical)
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0AA9(CRunningScript* thread)
    {
        auto gameVer   = CleoInstance.VersionManager.GetGameVersion();
        auto scriptVer = CLEO_GetScriptVersion(thread);

        bool result = (gameVer == GV_US10) || (scriptVer <= CLEO_VER_4_MIN && gameVer == GV_EU10);

        OPCODE_CONDITION_RESULT(result);
        return OR_CONTINUE;
    }

    // cleo_call
    // cleo_call [label] {numParams} [int] {params} [arguments]
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0AB1(CRunningScript* thread)
    {
        int label   = 0;
        auto callIP = thread->CurrentIP - 2; // back to start of opcode
        std::string moduleTxt;

        auto paramType = thread->PeekDataType();
        if (IsImmInteger(paramType) || IsVariable(paramType))
        {
            label = CLEO_GetIntOpcodeParam(thread); // label offset
        }
        else if (IsImmString(paramType) || IsVarString(paramType))
        {
            char tmp[MAX_STR_LEN + 1];
            auto str = ReadStringParam(thread, tmp, sizeof(tmp)); // string with module and export name
            if (str != nullptr)
            {
                moduleTxt = str;
            }
        }
        else
        {
            SUSPEND("Invalid type of first argument in opcode [0AB1]");
        }

        ScmFunction* scmFunc = new ScmFunction(thread, callIP);

        // parse module reference text
        if (!moduleTxt.empty())
        {
            auto pos = moduleTxt.find('@');
            if (pos == moduleTxt.npos)
            {
                SUSPEND("Invalid module reference '%s' in opcode [0AB1]", moduleTxt.c_str());
            }
            auto strExport = std::string_view(moduleTxt.data(), pos);
            auto strModule = std::string_view(moduleTxt.data() + pos + 1);

            // convert path from relative to script directory to relative to game directory
            auto modulePath = reinterpret_cast<CCustomScript*>(thread)->ResolvePath(strModule.data(), DIR_SCRIPT);

            // get export reference
            auto scriptRef = CleoInstance.ModuleSystem.GetExport(modulePath, strExport);
            if (!scriptRef.Valid())
            {
                SUSPEND(
                    "Not found module '%s' export '%s', requested by opcode [0AB1]", modulePath.c_str(),
                    moduleTxt.c_str()
                );
            }

            auto cs = reinterpret_cast<CCustomScript*>(thread);
            cs->SetScriptFileDir(FS::path(modulePath).parent_path().string().c_str());
            cs->SetScriptFileName(FS::path(modulePath).filename().string().c_str());
            cs->SetBaseIp(scriptRef.base);
            if (cs->IsCustom())
            {
                cs->SetCodeSize(scriptRef.size);
            }
            label = scriptRef.offset;
        }

        // "number of input parameters" opcode argument
        DWORD nParams = 0;
        paramType     = thread->PeekDataType();
        if (paramType != DT_END)
        {
            if (IsImmInteger(paramType))
            {
                nParams = CLEO_GetIntOpcodeParam(thread);
            }
            else
            {
                SUSPEND("Invalid type (%s) of the 'input param count' argument in opcode [0AB1]", ToKindStr(paramType));
            }
        }
        if (nParams)
        {
            auto nVarArg = GetVarArgCount(thread);
            if (nParams > nVarArg) // if less it means there are return params too
            {
                SUSPEND("Opcode [0AB1] declared %d input args, but provided %d", nParams, nVarArg);
            }

            if (nParams > 32)
            {
                SUSPEND("Argument count %d is out of supported range (32) of opcode [0AB1]", nParams);
            }
        }
        scmFunc->callArgCount = (BYTE)nParams;

        static SCRIPT_VAR arguments[32];

        // collect arguments
        for (DWORD i = 0; i < nParams; i++)
        {
            SCRIPT_VAR* arg = arguments + i;

            auto paramType = thread->PeekDataType();
            if (IsImmInteger(paramType) || IsVariable(paramType))
            {
                arg->dwParam = CLEO_GetIntOpcodeParam(thread);
            }
            else if (paramType == DT_FLOAT)
            {
                arg->fParam = CLEO_GetFloatOpcodeParam(thread);
            }
            else if (IsImmString(paramType) || IsVarString(paramType))
            {
                // imm string texts exists in script code, but without
                // terminator character. For strings stored in variables there
                // is no guarantee these will end with terminator. In both cases
                // copy is necessary to create proper c-string
                char tmp[MAX_STR_LEN + 1];
                auto str = ReadStringParam(thread, tmp, sizeof(tmp));
                scmFunc->stringParams.emplace_back(str);
                arg->pcParam = (char*)scmFunc->stringParams.back().c_str();
            }
            else
            {
                SUSPEND("Invalid argument type '0x%02X' in opcode [0AB1]", paramType);
            }
        }

        // all arguments read
        scmFunc->retnAddress = thread->GetBytePointer();

        // pass arguments as new scope local variables
        memcpy(thread->GetLocalVarPtr(), arguments, nParams * sizeof(SCRIPT_VAR));

        // initialize (clear) rest of new scope local variables
        if (CLEO_GetScriptVersion(thread) >= CLEO_VER_4_MIN) // CLEO 3 did not cleared local variables
        {
            memset(thread->GetLocalVarPtr(nParams), 0, (32 - nParams) * sizeof(SCRIPT_VAR));
        }

        // jump to label
        thread->Jump(label);
        return OR_CONTINUE;
    }

    // cleo_return
    // cleo_return {numRet} [int] {retParams} [arguments]
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0AB2(CRunningScript* thread)
    {
        auto returnParamCount = OPCODE_PEEK_VARARG_COUNT();
        if (returnParamCount)
        {
            auto paramType = thread->PeekDataType();
            if (!IsImmInteger(paramType))
            {
                SUSPEND("Invalid type of first argument in opcode [0AB2]");
            }
            DWORD declaredParamCount = CLEO_GetIntOpcodeParam(thread);

            if (returnParamCount - 1 < declaredParamCount) // minus 'num args' itself
            {
                SUSPEND(
                    "Opcode [0AB2] declared %d return args, but provided %d", declaredParamCount, returnParamCount - 1
                );
            }
            else if (returnParamCount - 1 > declaredParamCount) // more args than needed, not critical
            {
                LOG_WARNING(
                    thread, "Opcode [0AB2] declared %d return args, but provided %d in script %s", declaredParamCount,
                    returnParamCount - 1, ScriptInfoStr(thread).c_str()
                );
            }

            returnParamCount = declaredParamCount;
        }

        return CleoInstance.OpcodeSystem.CleoReturnGeneric(
            0x0AB2, thread, true, returnParamCount, !IsLegacyScript(thread)
        );
    }

    // set_cleo_shared_var
    // set_cleo_shared_var {index} [int] {value} [any]
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0AB3(CRunningScript* thread)
    {
        auto varIdx = OPCODE_READ_PARAM_INT();

        const auto VarCount = _countof(CScriptEngine::CleoVariables);
        if (varIdx < 0 || varIdx >= VarCount)
        {
            SUSPEND("Variable index '%d' out of supported range", varIdx);
        }

        CleoInstance.ScriptEngine.CleoVariables[varIdx] = OPCODE_READ_PARAM_ANY32();
        return OR_CONTINUE;
    }

    // get_cleo_shared_var
    // [var result: any] = get_cleo_shared_var {index} [int]
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0AB4(CRunningScript* thread)
    {
        auto varIdx = OPCODE_READ_PARAM_INT();

        const auto VarCount = _countof(CScriptEngine::CleoVariables);
        if (varIdx < 0 || varIdx >= VarCount)
        {
            SUSPEND("Variable index '%d' out of supported range", varIdx);
        }

        OPCODE_WRITE_PARAM_ANY32(CleoInstance.ScriptEngine.CleoVariables[varIdx]);
        return OR_CONTINUE;
    }

    // get_platform
    // [var platform: Platform] = get_platform
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_0DD5(CRunningScript* thread)
    {
        OPCODE_WRITE_PARAM_INT(PLATFORM_WINDOWS);
        return OR_CONTINUE;
    }

    // get_cleo_arg_count
    // [var count: int] = get_cleo_arg_count
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_2000(CRunningScript* thread)
    {
        auto cs = reinterpret_cast<CCustomScript*>(thread);

        ScmFunction* scmFunc = ScmFunction::Get(cs->GetScmFunction());
        if (scmFunc == nullptr)
        {
            SUSPEND("Quering argument count without preceding CLEO function call");
        }

        OPCODE_WRITE_PARAM_INT(scmFunc->callArgCount);
        return OR_CONTINUE;
    }

    // cleo_return_with
    // cleo_return_with {conditionResult} [bool] {retArgs} [arguments] (logical)
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_2002(CRunningScript* thread)
    {
        auto argCount = OPCODE_PEEK_VARARG_COUNT();
        if (argCount < 1)
        {
            SUSPEND("Opcode [2002] missing condition result argument");
        }

        auto result = OPCODE_READ_PARAM_BOOL();
        argCount--;

        OPCODE_CONDITION_RESULT(result);
        return CleoInstance.OpcodeSystem.CleoReturnGeneric(0x2002, thread, true, argCount);
    }

    // cleo_return_fail
    // cleo_return_fail [arguments] (logical)
    OpcodeResult __stdcall CCustomOpcodeSystem::opcode_2003(CRunningScript* thread)
    {
        auto argCount = OPCODE_PEEK_VARARG_COUNT();
        if (argCount != 0) // argument(s) not supported yet
        {
            SUSPEND("Too many arguments in opcode [2003]");
        }

        OPCODE_CONDITION_RESULT(false);
        return CleoInstance.OpcodeSystem.CleoReturnGeneric(0x2003, thread);
    }
} // namespace CLEO
