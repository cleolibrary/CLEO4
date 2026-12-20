jump @_cleo_exports_skip_fns

/// Returns address of a function exported from CLEO.asi
function FindCleoExport(name: string): optional int
    if int cleo = load_dynamic_library {fileName} "CLEO.asi"
    then
        int proc = get_dynamic_library_procedure {procName} name cleo
        free_dynamic_library cleo
        return proc
    end
end

/// Runs the code at `codePtr` (an address inside this script's code) in an "external script"
function CreateCustomScriptFromPtr(codePtr: int): optional int
    int self = get_this_script_struct
    int base = read_memory_with_offset {address} self {offset} 0x10 {size} 4 // BaseIP
    int offset = base - codePtr                                             // negative
    int before = get_script_struct_just_created

    if CreateCustomScript fn = FindCleoExport("_CLEO_CreateCustomScript@12")
    then
        fn(self, "dummy.cs", offset)
        // Extra vararg terminator is needed because the CLEO_CreateCustomScript consumes the one from 0AA5 itself
        hex
            00
        end

        int child = get_script_struct_just_created
        if child <> before
        then
            return child
        end

        trace "~r~CreateCustomScriptFromPtr: CLEO_CreateCustomScript failed"
        return
    end

    trace "~r~CreateCustomScriptFromPtr: CLEO_CreateCustomScript not found in CLEO.asi"
    return

    function CreateCustomScript<stdcall>(from: int, path: string, label: int)
end

/// Same as `CreateCustomScriptFromPtr`, but takes a label reference
function CreateCustomScriptFromLabel(label: int): optional int
    int codePtr = get_label_pointer label
    if int child = CreateCustomScriptFromPtr(codePtr)
    then
        return child
    end
    return
end

/// Is `script` a script known to CLEO? (parked, or pending deletion - but not a released one)
/// Never dereferences the pointer: it only walks the engine's script lists
function CLEO_IsValidScriptPtr(script: int): logical
    int result = 0
    if IsValidScriptPtr fn = FindCleoExport("_CLEO_IsValidScriptPtr@4")
    then
        result = fn(script)
    end
    result &= 0xFF
    return result <> 0

    function IsValidScriptPtr<stdcall>(script: int): int
end

/// Is `script` currently running? (false for suspended and pending-delete scripts)
function CLEO_IsScriptRunning(script: int): logical
    int result = 0
    if IsScriptRunning fn = FindCleoExport("_CLEO_IsScriptRunning@4")
    then
        result = fn(script)
    end
    result &= 0xFF
    return result <> 0

    function IsScriptRunning<stdcall>(script: int): int
end

/// Reads an int value from the [Plugins] section of cleo\.cleo_config.ini
function CLEO_GetConfigInt(key: string, defaultValue: int): int
    int result = defaultValue
    if GetConfigInt fn = FindCleoExport("_CLEO_GetConfigInt@8")
    then
        result = fn(key, defaultValue)
    end
    return result

    function GetConfigInt<stdcall>(key: string, defaultValue: int): int
end

/// Writes an int value to the [Plugins] section of cleo\.cleo_config.ini (updates the cache too)
function CLEO_SetConfigInt(key: string, value: int): logical
    int result = 0
    if SetConfigInt fn = FindCleoExport("_CLEO_SetConfigInt@8")
    then
        result = fn(key, value)
    end
    result &= 0xFF
    return result <> 0

    function SetConfigInt<stdcall>(key: string, value: int): int
end

:_cleo_exports_skip_fns
