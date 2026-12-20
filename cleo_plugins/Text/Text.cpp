#include "plugin.h"
#include "CLEO.h"
#include "CLEO_Utils.h"
#include "ScriptDrawing.h"
#include "CTextManager.h"
#include "CMenuManager.h"
#include <CGame.h>
#include <CHud.h>
#include <CMessages.h>
#include <CModelInfo.h>
#include <CTheScripts.h>
#include <CMissionCleanup.h>
#include <CTxdStore.h>
#include <CText.h>
#include <shlwapi.h>

using namespace CLEO;
using namespace plugin;

class Text
{
  public:
    static ScriptDrawing scriptDrawing;
    static CTextManager textManager;

    static const size_t MessageQueueSize = 8;  // matches CMessages::BriefMessages queue size
    static const size_t BriefSize        = 20; // matches CMessages::PreviousBriefs count
    static const size_t BigStylesCount   = 7;  // matches CMessages::BIGMessages count

    static size_t queueIdx;
    static size_t briefIdx;

    static char messageQueue[MessageQueueSize][400];
    static char bigMessages[BigStylesCount][MAX_STR_LEN + 1];
    static char briefs[BriefSize][400];

    static WORD genericLabelCounter;

    bool m_initialized = false;
    MemPatch m_patchCTextGet;

    Text()
    {
        if (!PluginCheckCleoVersion()) return;

        // register opcodes
        CLEO_RegisterOpcode(0x0390, opcode_0390); // load_texture_dictionary
        CLEO_RegisterOpcode(0x0391, opcode_0391); // remove_texture_dictionary
        CLEO_RegisterOpcode(0x0ACA, opcode_0ACA); // print_help_string
        CLEO_RegisterOpcode(0x0ACB, opcode_0ACB); // print_big_string
        CLEO_RegisterOpcode(0x0ACC, opcode_0ACC); // print_string
        CLEO_RegisterOpcode(0x0ACD, opcode_0ACD); // print_string_now
        CLEO_RegisterOpcode(0x0ACE, opcode_0ACE); // print_help_formatted
        CLEO_RegisterOpcode(0x0ACF, opcode_0ACF); // print_big_formatted
        CLEO_RegisterOpcode(0x0AD0, opcode_0AD0); // print_formatted
        CLEO_RegisterOpcode(0x0AD1, opcode_0AD1); // print_formatted_now

        CLEO_RegisterOpcode(0x0AD3, opcode_0AD3); // string_format
        CLEO_RegisterOpcode(0x0AD4, opcode_0AD4); // scan_string
        CLEO_RegisterOpcode(0x0ADB, opcode_0ADB); // get_name_of_vehicle_model

        CLEO_RegisterOpcode(0x0ADE, opcode_0ADE); // get_text_label_string
        CLEO_RegisterOpcode(0x0ADF, opcode_0ADF); // add_text_label
        CLEO_RegisterOpcode(0x0AE0, opcode_0AE0); // remove_text_label

        CLEO_RegisterOpcode(0x0AED, opcode_0AED); // string_float_format

        CLEO_RegisterOpcode(0x2600, opcode_2600); // is_text_empty
        CLEO_RegisterOpcode(0x2601, opcode_2601); // is_text_equal
        CLEO_RegisterOpcode(0x2602, opcode_2602); // is_text_in_text
        CLEO_RegisterOpcode(0x2603, opcode_2603); // is_text_prefix
        CLEO_RegisterOpcode(0x2604, opcode_2604); // is_text_sufix
        CLEO_RegisterOpcode(0x2605, opcode_2605); // display_text_formatted
        CLEO_RegisterOpcode(0x2606, opcode_2606); // load_fxt
        CLEO_RegisterOpcode(0x2607, opcode_2607); // unload_fxt
        CLEO_RegisterOpcode(0x2608, opcode_2608); // get_text_length
        CLEO_RegisterOpcode(0x2609, opcode_2609); // add_text_label_formatted

        // register event callbacks
        CLEO_RegisterCallback(eCallbackId::GameBegin, OnGameBegin);
        CLEO_RegisterCallback(eCallbackId::GameProcessBefore, OnGameProcessBefore);
        CLEO_RegisterCallback(eCallbackId::GameEnd, OnGameEnd);

        CLEO_RegisterCallback(eCallbackId::ScriptProcessBefore, OnScriptBeforeProcess);
        CLEO_RegisterCallback(eCallbackId::ScriptProcessAfter, OnScriptAfterProcess);
        CLEO_RegisterCallback(eCallbackId::ScriptUnregister, OnScriptUnregister);
        CLEO_RegisterCallback(eCallbackId::ScriptDraw, OnScriptDraw);
        CLEO_RegisterCallback(eCallbackId::DrawingFinished, OnDrawingFinished);
    }

    ~Text()
    {
        CLEO_UnregisterCallback(eCallbackId::GameBegin, OnGameBegin);
        CLEO_UnregisterCallback(eCallbackId::GameProcessBefore, OnGameProcessBefore);
        CLEO_UnregisterCallback(eCallbackId::GameEnd, OnGameEnd);

        CLEO_UnregisterCallback(eCallbackId::ScriptProcessBefore, OnScriptBeforeProcess);
        CLEO_UnregisterCallback(eCallbackId::ScriptProcessAfter, OnScriptAfterProcess);
        CLEO_UnregisterCallback(eCallbackId::ScriptUnregister, OnScriptUnregister);
        CLEO_UnregisterCallback(eCallbackId::ScriptDraw, OnScriptDraw);
        CLEO_UnregisterCallback(eCallbackId::DrawingFinished, OnDrawingFinished);

        m_patchCTextGet.Apply(); // undo hook
    }

    static void __stdcall OnGameBegin(DWORD saveSlot) { textManager.LoadFxts(); }

    static void __stdcall OnGameProcessBefore() { genericLabelCounter = 0; }

    static void __stdcall OnGameEnd() { textManager.Clear(); }

    static bool __stdcall OnScriptBeforeProcess(CLEO::CRunningScript* pScript)
    {
        scriptDrawing.ScriptProcessingBegin(pScript);
        return true;
    }

    static void __stdcall OnScriptAfterProcess(CLEO::CRunningScript* pScript)
    {
        scriptDrawing.ScriptProcessingEnd(pScript);
    }

    static void __stdcall OnScriptUnregister(CLEO::CRunningScript* pScript) { scriptDrawing.ScriptUnregister(pScript); }

    static void __stdcall OnScriptDraw(bool beforeFade) { scriptDrawing.Draw(beforeFade); }

    static void WINAPI OnDrawingFinished()
    {
        // late initialization
        if (!instance.m_initialized)
        {
            instance.m_patchCTextGet = MemPatchJump(gaddrof(CText::Get), &HOOK_CTextGet);

            instance.m_initialized = true;
        }
    }

    // hook of game's CText::Get
    static const char* __fastcall HOOK_CTextGet(CText* text, int dummy, const char* gxt)
    {
        if ((gxt[0] == '\0') || (gxt[0] == ' ')) return "";

        // check CLEO's texts
        auto result = Text::textManager.LocateFxt(gxt);
        if (result != nullptr) return result;

        // call original function
        instance.m_patchCTextGet.Apply(); // restore original function code
        result = text->Get(gxt);
        MemPatchJump(gaddrof(CText::Get), &HOOK_CTextGet); // reinstall our hook

        return result;
    }

    static bool CanThisTextBeAddedToBrief(const char* text)
    {
        if (!CTheScripts::bAddNextMessageToPreviousBriefs) return false;

        for (const auto& brief : CMessages::PreviousBriefs)
        {
            const auto briefText = brief.m_pText;
            if (briefText && strcmp(briefText, text) == 0) return false;
        }
        return true;
    }

    static char* PrepareThisTextForBrief(const char* text)
    {
        briefIdx      = (briefIdx + 1) % BriefSize;
        char* msgSlot = briefs[briefIdx];

        for (auto& brief : CMessages::PreviousBriefs)
        {
            // stale pointer eviction: prevents the game's pointer-based brief dedup from rejecting the insertion
            const auto briefText = brief.m_pText;
            if (briefText == msgSlot) brief.m_pText = nullptr;
        }

        // put the message into a free slot in the static buffer to get a persistent pointer
        const auto msgSlotSize = sizeof(briefs[briefIdx]);
        strncpy_s(msgSlot, msgSlotSize, text, msgSlotSize - 1);

        return msgSlot;
    }

    static void PrintHelp(CLEO::CRunningScript* thread, const char* text)
    {
        CHud::SetHelpMessage(text, true, false, false);

        if (IsLegacyScript(thread)) return;

        if (CanThisTextBeAddedToBrief(text))
        {
            CMessages::AddToPreviousBriefArray(PrepareThisTextForBrief(text), -1, -1, -1, -1, -1, -1, 0);
        }

        CTheScripts::bAddNextMessageToPreviousBriefs = true;
    }

    static void AddToMessageQueue(CLEO::CRunningScript* pScript, const char* text, int time, bool now)
    {
        /*
            CLEO 4: show subtitle ~z~ regarless of "Show Subtitles"; no brief update ever
            CLEO 5: show subtitle ~z~ only if "Show Subtitles" is ON; update brief if needed

            Both: Queue messages; if the queue is full, skip the next message, unless it's a NOW message.
        */

        const auto isLegacy = IsLegacyScript(pScript);

        auto display = true;

        if (!now &&
            std::none_of(std::begin(CMessages::BriefMessages), std::end(CMessages::BriefMessages), [](const auto& msg) {
                return msg.m_pText == nullptr;
            }))
        {
            // no room in the message queue for the queued message
            display = false;
        }

        if (display && !isLegacy)
        {
            if (!FrontEndMenuManager.m_bPrefsShowSubtitles && StringStartsWith(text, "~z~", false))
            {
                // in CLEO5 if message starts with ~z~ and subtitles are off, don't show the message
                display = false;
            }
        }

        if (display)
        {
            // put the message into a free slot in the static buffer to get a persistent pointer
            queueIdx           = (queueIdx + 1) % MessageQueueSize;
            char* messageSlot  = messageQueue[queueIdx];
            const auto bufSize = sizeof(messageQueue[queueIdx]);
            strncpy_s(messageSlot, bufSize, text, bufSize - 1);

            // check game brief and decide whether this message can be added to it.
            // Note: legacy scripts never modify the game brief.
            const auto addToBrief = !isLegacy && CanThisTextBeAddedToBrief(text);

            if (addToBrief)
            {
                messageSlot = PrepareThisTextForBrief(text);
            }

            if (now)
            {
                CMessages::AddMessageJumpQ(messageSlot, time, false, addToBrief);
            }
            else
            {
                CMessages::AddMessage(messageSlot, time, false, addToBrief);
            }
        }
        if (!isLegacy) CTheScripts::bAddNextMessageToPreviousBriefs = true;
    }

    // 0390=1,load_texture_dictionary %1s%
    static OpcodeResult __stdcall opcode_0390(CLEO::CRunningScript* thread)
    {
        if (!thread->IsCustom())
        {
            return CLEO_CallNativeOpcode(thread, 0x0390); // call original opcode
        }

        auto cursor = thread->GetBytePointer();
        OPCODE_READ_PARAM_STRING(txdName);

        // check if this TXD has been loaded already, and if so, load from the cache
        if (instance.scriptDrawing.IsTxdLoaded(thread, txdName))
        {
            instance.scriptDrawing.MakeActiveTxd(thread, txdName);
            return OR_CONTINUE;
        }

        // prevent this TXD to be stored in the mission cleanup list.
        auto bUseMissionCleanup    = thread->bUseMissionCleanup;
        thread->bUseMissionCleanup = false;

        // rewind position and call the original opcode
        thread->SetIp(cursor);
        auto result                = CLEO_CallNativeOpcode(thread, 0x0390);
        thread->bUseMissionCleanup = bUseMissionCleanup;

        // cache this TXD
        instance.scriptDrawing.StoreTxd(thread, txdName);
        return result;
    }

    // 0391=0,remove_texture_dictionary
    static OpcodeResult __stdcall opcode_0391(CLEO::CRunningScript* thread)
    {
        if (thread->IsCustom())
        {
            // CLEO unloads all textures when the custom script ends.
            // See https://github.com/cleolibrary/CLEO5/wiki/Script-TXD-Issues
            return OR_CONTINUE;
        }
        return CLEO_CallNativeOpcode(thread, 0x0391);
    }

    // 0ACA=1,print_help_string %1d%
    static OpcodeResult __stdcall opcode_0ACA(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(text);
        PrintHelp(thread, text);
        return OR_CONTINUE;
    }

    // 0ACB=3,print_big_string %1d% time %2d% style %3d%
    static OpcodeResult __stdcall opcode_0ACB(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(text);
        auto time  = OPCODE_READ_PARAM_INT();
        auto style = OPCODE_READ_PARAM_INT();

        auto styleIdx    = std::clamp(style - 1, 0, (int)BigStylesCount - 1);
        auto& bigMessage = bigMessages[styleIdx];

        strncpy_s(bigMessage, text, sizeof(bigMessage) - 1);
        CMessages::AddBigMessage(bigMessage, time, styleIdx);
        return OR_CONTINUE;
    }

    // 0ACC=2,print_string %1d% time %2d%
    static OpcodeResult __stdcall opcode_0ACC(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(text);
        auto time = OPCODE_READ_PARAM_INT();
        AddToMessageQueue(thread, text, time, false);
        return OR_CONTINUE;
    }

    // 0ACD=2,print_string_now %1d% time %2d%
    static OpcodeResult __stdcall opcode_0ACD(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(text);
        auto time = OPCODE_READ_PARAM_INT();
        AddToMessageQueue(thread, text, time, true);
        return OR_CONTINUE;
    }

    // 0ACE=-1,print_help_formatted %1d%
    static OpcodeResult __stdcall opcode_0ACE(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING_FORMATTED(text);
        PrintHelp(thread, text);
        return OR_CONTINUE;
    }

    // 0ACF=-1,print_big_formatted %1d% time %2d% style %3d%
    static OpcodeResult __stdcall opcode_0ACF(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(format);
        auto time  = OPCODE_READ_PARAM_INT();
        auto style = OPCODE_READ_PARAM_INT();
        OPCODE_READ_PARAMS_FORMATTED(format, text);

        auto styleIdx    = std::clamp(style - 1, 0, (int)BigStylesCount - 1);
        auto& bigMessage = bigMessages[styleIdx];

        strncpy_s(bigMessage, text, sizeof(bigMessage) - 1);
        CMessages::AddBigMessage(bigMessage, time, styleIdx);
        return OR_CONTINUE;
    }

    // 0AD0=-1,print_formatted %1d% time %2d%
    static OpcodeResult __stdcall opcode_0AD0(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(format);
        auto time = OPCODE_READ_PARAM_INT();
        OPCODE_READ_PARAMS_FORMATTED(format, text);
        AddToMessageQueue(thread, text, time, false);
        return OR_CONTINUE;
    }

    // 0AD1=-1,print_formatted_now %1d% time %2d%
    static OpcodeResult __stdcall opcode_0AD1(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(format);
        auto time = OPCODE_READ_PARAM_INT();
        OPCODE_READ_PARAMS_FORMATTED(format, text);
        AddToMessageQueue(thread, text, time, true);
        return OR_CONTINUE;
    }

    // 0AD3=-1,string %1d% format %2d% ...
    static OpcodeResult __stdcall opcode_0AD3(CLEO::CRunningScript* thread)
    {
        auto result = OPCODE_READ_PARAM_OUTPUT_VAR_STRING();
        OPCODE_READ_PARAM_STRING_FORMATTED(text);

        OPCODE_WRITE_PARAM_VAR_STRING(result, text);
        return OR_CONTINUE;
    }

    // 0AD4=-1,%3d% = scan_string %1d% format %2d%  //IF and SET
    static OpcodeResult __stdcall opcode_0AD4(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(src);
        OPCODE_READ_PARAM_STRING(format);

        auto readCount = OPCODE_READ_PARAM_OUTPUT_VAR_INT(); // store_to

        // format string tokens processing helper
        const char* formatPos = format;
        auto GetNextTokenType = [&]() {
            while (true)
            {
                if (*formatPos == '\0') return DT_END;

                if (*formatPos == '%') // formatting sequence start
                {
                    if (formatPos[1] == '%' || // escaped % character
                        formatPos[1] == '*')   // sscanf non-capturing token
                    {
                        formatPos += 2;
                        continue;
                    }

                    while (true)
                    {
                        formatPos++; // next char
                        if (*formatPos == '\0')
                        {
                            return DT_INVALID;
                        }

                        // width specification
                        if (*formatPos >= '0' && *formatPos <= '9')
                        {
                            formatPos++;
                            continue;
                        }

                        switch (*formatPos)
                        {
                        case 's':
                            return DT_STRING;
                        default:
                            return DT_VAR; // any32. TODO: actually parse and verify other types?
                        }
                    }
                }

                formatPos++;
            }
        };

        // collect provided by caller store_to variables
        size_t outputParamCount = 0;
        SCRIPT_VAR* outputParams[35];
        struct StringParamDesc
        {
            bool used = false;
            StringParamBufferInfo target;
            std::string str;
        } stringParams[35];

        for (int i = 0; i < 35; i++)
        {
            auto paramType = thread->PeekDataType();

            auto formatTokenType = GetNextTokenType();
            if (formatTokenType == DT_INVALID)
            {
                SUSPEND("Invalid string format sequence ('%s')", format);
            }

            if (paramType == DT_END)
            {
                if (formatTokenType != DT_END)
                {
                    SUSPEND_COMPAT("Too many format specifiers in format string %s", format);
                }

                // Match CLEO4 behavior: missing output slots are explicit null pointers.
                // It crashes loudly when there is not enough output variables for the extracted values
                // instead of silent memory corruption.
                for (int j = i; j < 35; j++)
                {
                    outputParams[j] = nullptr;
                }
                break;
            }

            // Extra output variables are ignored and left unmodified to match sscanf behavior.

            if (IsVarString(paramType))
            {
                if (!IsStrictValidation(thread))
                {
                    // older CLEOs did not care about string variable size limitations
                    // just give pointer to the variable's data and allow overflow depending on input data
                    outputParams[i] = CLEO_GetPointerToScriptVariable(thread);
                }
                else
                {
                    stringParams[i].used   = true;
                    stringParams[i].target = OPCODE_READ_PARAM_OUTPUT_VAR_STRING();

                    stringParams[i].str.resize(MAX_STR_LEN); // temp storage
                    outputParams[i] = (SCRIPT_VAR*)stringParams[i].str.data();
                }
            }
            else if (formatTokenType == DT_STRING) // `%s`
            {
                auto ptr        = OPCODE_READ_PARAM_PTR();
                outputParams[i] = (SCRIPT_VAR*)ptr;
            }
            else
            {
                outputParams[i] = OPCODE_READ_PARAM_OUTPUT_VAR_ANY32();
            }

            outputParamCount++;
        }
        CLEO_SkipUnusedVarArgs(thread); // and var args terminator

#pragma warning(suppress : 4996) // sscanf_s would expect additional arg after each %s arg
        *readCount = sscanf(
            src, format, outputParams[0], outputParams[1], outputParams[2], outputParams[3], outputParams[4],
            outputParams[5], outputParams[6], outputParams[7], outputParams[8], outputParams[9], outputParams[10],
            outputParams[11], outputParams[12], outputParams[13], outputParams[14], outputParams[15], outputParams[16],
            outputParams[17], outputParams[18], outputParams[19], outputParams[20], outputParams[21], outputParams[22],
            outputParams[23], outputParams[24], outputParams[25], outputParams[26], outputParams[27], outputParams[28],
            outputParams[29], outputParams[30], outputParams[31], outputParams[32], outputParams[33], outputParams[34]
        );

        // transfer string params to target variables
        for (auto& p : stringParams)
        {
            if (p.used) OPCODE_WRITE_PARAM_VAR_STRING(p.target, p.str.c_str());
        }

        OPCODE_CONDITION_RESULT(outputParamCount == *readCount);
        return OR_CONTINUE;
    }

    // 0ADB=2,%2d% = car_model %1d% name
    static OpcodeResult __stdcall opcode_0ADB(CLEO::CRunningScript* thread)
    {
        auto modelIndex = OPCODE_READ_PARAM_UINT();

        CVehicleModelInfo* model;
        // if 1.0 US, prefer GetModelInfo function - makes it compatible with fastman92's limit adjuster
        if (CLEO_GetGameVersion() == CLEO::GV_US10)
            model = plugin::CallAndReturn<CVehicleModelInfo*, 0x403DA0, int>(modelIndex);
        else
            model = reinterpret_cast<CVehicleModelInfo*>(CModelInfo::ms_modelInfoPtrs[modelIndex]);

        auto str = std::string(std::string_view(model->m_szGameName, sizeof(model->m_szGameName))); // to proper cstr

        OPCODE_WRITE_PARAM_STRING(str.c_str());
        return OR_CONTINUE;
    }

    // 0ADE=2,%2d% = text_by_GXT_entry %1d%
    static OpcodeResult __stdcall opcode_0ADE(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING_LEN(gxt, 7); // GXT labels can be max 7 character long

        auto txt = textManager.Get(gxt);

        if (IsVarString(thread->PeekDataType()))
        {
            OPCODE_WRITE_PARAM_STRING(txt);
        }
        else
        {
            OPCODE_WRITE_PARAM_PTR(txt); // address of the text
        }
        return OR_CONTINUE;
    }

    // 0ADF=2,add_dynamic_GXT_entry %1d% text %2d%
    static OpcodeResult __stdcall opcode_0ADF(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING_LEN(gxt, 7); // GXT labels can be max 7 character long
        OPCODE_READ_PARAM_STRING(txt);

        textManager.AddFxt(gxt, txt);
        return OR_CONTINUE;
    }

    // 0AE0=1,remove_dynamic_GXT_entry %1d%
    static OpcodeResult __stdcall opcode_0AE0(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING_LEN(gxt, 7); // GXT labels can be max 7 character long

        textManager.RemoveFxt(gxt);
        return OR_CONTINUE;
    }

    // 0AED=3,%3d% = float %1d% to_string_format %2d%
    static OpcodeResult __stdcall opcode_0AED(CLEO::CRunningScript* thread)
    {
        // this opcode is useless now
        auto val = OPCODE_READ_PARAM_FLOAT();
        OPCODE_READ_PARAM_STRING(format);

        char result[32];
        sprintf_s(result, sizeof(result), format, val);

        OPCODE_WRITE_PARAM_STRING(result);
        return OR_CONTINUE;
    }

    // 2600=1,  is_text_empty %1s%
    static OpcodeResult __stdcall opcode_2600(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(str);

        OPCODE_CONDITION_RESULT(str[0] == '\0');
        return OR_CONTINUE;
    }

    // 2601=3,  is_text_equal %1s% another %2s% ignore_case %3d%
    static OpcodeResult __stdcall opcode_2601(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(a);
        OPCODE_READ_PARAM_STRING(b);
        auto ignoreCase = OPCODE_READ_PARAM_BOOL();

        auto result = ignoreCase ? _stricmp(a, b) : strcmp(a, b);

        OPCODE_CONDITION_RESULT(result == 0);
        return OR_CONTINUE;
    }

    // 2602=3,  is_text_in_text %1s% sub_text %2s% ignore_case %3d%
    static OpcodeResult __stdcall opcode_2602(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(str);
        OPCODE_READ_PARAM_STRING(substr);
        auto ignoreCase = OPCODE_READ_PARAM_BOOL();

        if (substr[0] == '\0')
        {
            OPCODE_CONDITION_RESULT(true);
            return OR_CONTINUE;
        }

        auto result = ignoreCase ? StrStrIA(str, substr) : strstr(str, substr);

        OPCODE_CONDITION_RESULT(result != nullptr);
        return OR_CONTINUE;
    }

    // 2603=3,  is_text_prefix %1s% prefix %2s% ignore_case %3d%
    static OpcodeResult __stdcall opcode_2603(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(str);
        OPCODE_READ_PARAM_STRING(prefix);
        auto ignoreCase = OPCODE_READ_PARAM_BOOL();

        auto prefixLen = strlen(prefix);
        auto result    = ignoreCase ? _strnicmp(str, prefix, prefixLen) : strncmp(str, prefix, prefixLen);

        OPCODE_CONDITION_RESULT(result == 0);
        return OR_CONTINUE;
    }

    // 2604=3,  is_text_sufix %1s% sufix %2s% ignore_case %3d%
    static OpcodeResult __stdcall opcode_2604(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(str);
        OPCODE_READ_PARAM_STRING(sufix);
        auto ignoreCase = OPCODE_READ_PARAM_BOOL();

        auto strLen   = strlen(str);
        auto sufixLen = strlen(sufix);

        if (sufixLen > strLen)
        {
            OPCODE_CONDITION_RESULT(false);
            return OR_CONTINUE;
        }

        auto offset = strLen - sufixLen;
        auto result = ignoreCase ? _stricmp(str + offset, sufix) : strcmp(str + offset, sufix);

        OPCODE_CONDITION_RESULT(result == 0);
        return OR_CONTINUE;
    }

    // 2605=-1,display_text_formatted offset_left %1d% offset_top %2d% format %3d% args
    static OpcodeResult __stdcall opcode_2605(CLEO::CRunningScript* thread)
    {
        auto posX = OPCODE_READ_PARAM_FLOAT();
        auto posY = OPCODE_READ_PARAM_FLOAT();
        OPCODE_READ_PARAM_STRING_FORMATTED(text);

        if (CTheScripts::NumberOfIntroTextLinesThisFrame >= 0x60) // GTA SA CTheScripts::IntroTextLines capacity
        {
            LOG_WARNING(thread, "Display text limit (%d) exceeded in script %s", 0x60, ScriptInfoStr(thread).c_str());
            return OR_CONTINUE;
        }

        // new generic GXT label
        // includes unprintable character, to ensure there will be no collision with user GXT labels
        char gxt[9] = {0x01, 'C', 'L', 'E', 0x00, 0x00, 0x00, 0x00, 0x00}; // enough space for even worst case scenario
        _itoa_s(genericLabelCounter, gxt + 4, sizeof(gxt) - 4, 36);        // 0xFFFF -> "1ekf"
        genericLabelCounter++;

        textManager.AddFxt(gxt, text);

        auto& draw = CTheScripts::IntroTextLines[CTheScripts::NumberOfIntroTextLinesThisFrame];
        memcpy(&draw.xPosition, &posX, sizeof(draw.xPosition)); // invalid type in Plugin SDK. Just copy memory
        memcpy(&draw.yPosition, &posY, sizeof(draw.yPosition));
        strcpy_s(draw.text, gxt);

        CTheScripts::NumberOfIntroTextLinesThisFrame++;

        return OR_CONTINUE;
    }

    // 2606=1,  load_fxt %1d%
    static OpcodeResult __stdcall opcode_2606(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_FILEPATH(filename);

        size_t added = 0;
        try
        {
            std::ifstream stream(filename);
            added = textManager.ParseFxtFile(stream, true, false);
        }
        catch (std::exception& ex)
        {
            LOG_WARNING(0, "Loading of FXT file '%s' failed: \n%s", filename, ex.what());
        }

        OPCODE_CONDITION_RESULT(added != 0);
        return OR_CONTINUE;
    }

    // 2607=1,  unload_fxt %1d%
    static OpcodeResult __stdcall opcode_2607(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_FILEPATH(filename);

        size_t removed = 0;
        try
        {
            std::ifstream stream(filename);
            removed = textManager.ParseFxtFile(stream, true, true);
        }
        catch (std::exception& ex)
        {
            LOG_WARNING(0, "Unloading of FXT file '%s' failed: \n%s", filename, ex.what());
        }

        OPCODE_CONDITION_RESULT(removed != 0);
        return OR_CONTINUE;
    }

    // 2608=3,get_text_length %1d% store_to %2d%
    static OpcodeResult __stdcall opcode_2608(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING(str);

        auto result = strlen(str);

        OPCODE_WRITE_PARAM_INT(result);
        return OR_CONTINUE;
    }

    // 2609=-1,add_text_label_formatted %1d% args %2d%
    static OpcodeResult __stdcall opcode_2609(CLEO::CRunningScript* thread)
    {
        OPCODE_READ_PARAM_STRING_LEN(gxt, 7); // GXT labels can be max 7 character long
        OPCODE_READ_PARAM_STRING_FORMATTED(str);

        textManager.AddFxt(gxt, str);

        return OR_CONTINUE;
    }
} instance;

ScriptDrawing Text::scriptDrawing;
CTextManager Text::textManager;

size_t Text::queueIdx = 0;
size_t Text::briefIdx = 0;

char Text::messageQueue[Text::MessageQueueSize][400];
char Text::briefs[Text::BriefSize][400];
char Text::bigMessages[Text::BigStylesCount][MAX_STR_LEN + 1];

WORD Text::genericLabelCounter;

// exports

extern "C" __declspec(dllexport) RwTexture* GetScriptTexture(CLEO::CRunningScript* script, DWORD slot)
{
    return instance.scriptDrawing.GetScriptTexture(script, slot);
}
