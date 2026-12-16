#pragma once
#include "..\cleo_sdk\CLEO.h"
#include "CDebug.h"

namespace CLEO
{
    struct ScmFunction
    {
        static constexpr size_t Store_Size    = 0x400;
        static constexpr size_t Default_Index = 1;
        static ScmFunction* store[Store_Size];
        static size_t allocationPlace; // contains an index of last allocated object
        static ScmFunction* Get(unsigned short idx);
        static void Release(unsigned short idx);
        static void Clear();

        unsigned short prevScmFunctionId, thisScmFunctionId;
        BYTE callArgCount = 0; // args provided to cleo_call
        BYTE* callIP;          // address of 0AB1 for error messages

        // saved nesting context state
        void* savedBaseIP;
        size_t savedCodeSize; // Custom Scripts only
        BYTE* retnAddress;
        BYTE* savedStack[8]; // gosub stack
        WORD savedSP;
        SCRIPT_VAR savedTls[32];
        std::list<std::string> stringParams; // texts with this scope lifetime
        bool savedCondResult;
        eLogicalOperation savedLogicalOp;
        bool savedNotFlag;
        std::string savedScriptFileDir;  // modules switching
        std::string savedScriptFileName; // modules switching

        void* operator new(size_t size);
        void operator delete(void* mem);
        ScmFunction(CRunningScript* thread, BYTE* callIP);

        size_t GetCallStackSize() const;

        void Return(CRunningScript* thread);
    };
} // namespace CLEO
