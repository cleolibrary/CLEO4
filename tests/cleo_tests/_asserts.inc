jump @_cleo_asserts_skip_fns

/// checks if bool value is true (different than 0)
function assert_true(flag: int)
    _cleo_tester_increment_assert()
    if
        flag == false
    then
        _cleo_tester_fail()
        trace "~g~~h~~h~TRUE~s~ expected~n~~r~~h~~h~%d~s~ occured" flag
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if bool value is false
function assert_false(flag: int)
    _cleo_tester_increment_assert()
    if
        flag <> false
    then
        _cleo_tester_fail()
        trace "~g~~h~~h~FALSE~s~ expected~n~~r~~h~~h~%d~s~ occured" flag
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if condition result value is true
:assert_result_true
goto_if_false @_assert_result_true
_cleo_tester_increment_assert()
return

:_assert_result_true
_cleo_tester_increment_assert()
_cleo_tester_fail()
trace "~s~Condition result is ~r~~h~~h~FALSE~s~, expected ~g~~h~~h~TRUE~s~"
breakpoint
terminate_this_custom_script
return

/// checks if condition result value is false
:assert_result_false
goto_if_false @_assert_result_false

_cleo_tester_increment_assert()
_cleo_tester_fail()
trace "~s~Condition result is ~r~~h~~h~TRUE~s~, expected ~g~~h~~h~FALSE~s~"
breakpoint
terminate_this_custom_script

:_assert_result_false
_cleo_tester_increment_assert()
return

/// checks if two int values are equal, otherwise stops the test execution
function assert_eq(actual: int, expected: int)
    _cleo_tester_increment_assert()
    if
        actual <> expected
    then
        _cleo_tester_fail()
        trace "~g~~h~~h~%08X~s~ expected~n~~r~~h~~h~%08X~s~ occured" expected actual
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if two int values are not equal, otherwise stops the test execution
function assert_neq(actual: int, expected: int)
    _cleo_tester_increment_assert()
    if
        actual == expected
    then
        _cleo_tester_fail()
        trace "~s~Expected value different than ~r~~h~~h~%08X~s~" actual
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if int value is within specified range, otherwise stops the test execution
function assert_range(actual: int, expectedMin: int, expectedMax: int)
    _cleo_tester_increment_assert()
    if or
        actual < expectedMin
        actual > expectedMax
    then
        _cleo_tester_fail()
        trace "~g~~h~~h~%08X to %08X~s~ expected~n~~r~~h~~h~%08X~s~ occured" expectedMin expectedMax actual
        breakpoint
        terminate_this_custom_script
    end
end

// checks if int value is equal to one of two specified values, otherwise stops the test execution
function assert_one_of_2(actual: int, expected1: int, expected2: int)
    _cleo_tester_increment_assert()
    if and
        actual <> expected1
        actual <> expected2
    then
        _cleo_tester_fail()
        trace "~g~~h~~h~%08X or %08X~s~ expected~n~~r~~h~~h~%08X~s~ occured" expected1 expected2 actual
        breakpoint
        terminate_this_custom_script
    end
end

// checks if int value is equal to one of three specified values, otherwise stops the test execution
function assert_one_of_3(actual: int, expected1: int, expected2: int, expected3: int)
    _cleo_tester_increment_assert()
    if and
        actual <> expected1
        actual <> expected2
        actual <> expected3
    then
        _cleo_tester_fail()
        trace "~g~~h~~h~%08X, %08X or %08X~s~ expected~n~~r~~h~~h~%08X~s~ occured" expected1 expected2 expected3 actual
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if two float values are equal, otherwise stops the test execution
function assert_eqf(actual: float, expected: float)
    _cleo_tester_increment_assert()
    if
        actual <> expected
    then
        _cleo_tester_fail()
        trace "~g~~h~~h~%f~s~ expected~n~~r~~h~~h~%f~s~ occured" expected actual
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if two float values are not equal, otherwise stops the test execution
function assert_neqf(actual: float, expected: float)
    _cleo_tester_increment_assert()
    if
        actual == expected
    then
        _cleo_tester_fail()
        trace "~s~Expected value different than ~r~~h~~h~%f~s~" actual
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if float value is within specified range, otherwise stops the test execution
function assert_rangef(actual: float, expectedMin: float, expectedMax: float)
    _cleo_tester_increment_assert()
    if or
        actual < expectedMin
        actual > expectedMax
    then
        _cleo_tester_fail()
        trace "~g~~h~~h~%f to %f~s~ expected~n~~r~~h~~h~%f~s~ occured" expectedMin expectedMax actual
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if value is a valid pointer, otherwise stops the test execution
function assert_ptr(ptr: int)
    _cleo_tester_increment_assert()
    _assert_ptr(ptr)
end

/// checks if value is not 0, otherwise stops the test execution
function assert(flag: int)
    _cleo_tester_increment_assert()
    if
        flag == 0
    then
        _cleo_tester_fail()
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if two string values are equal, otherwise stops the test execution
function assert_eqs(actual: string, expected: string)
    _cleo_tester_increment_assert()
    _assert_ptr(actual)
    _assert_ptr(expected)
    if
        not is_text_equal {text} actual {another} expected {ignoreCase} false
    then
        _cleo_tester_fail()
        trace "`~g~~h~~h~%s~s~` expected~n~`~r~~h~~h~%s~s~` occured" expected actual
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if two string values are not equal, otherwise stops the test execution
function assert_neqs(actual: string, expected: string)
    _cleo_tester_increment_assert()
    _assert_ptr(actual)
    _assert_ptr(expected)
    if
        is_text_equal {text} actual {another} expected {ignoreCase} false
    then
        _cleo_tester_fail()
        trace "~s~Expected value different than `~r~~h~~h~%s~s~`" actual
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if string starts with prefix, otherwise stops the test execution
function assert_prefix(actual: string, expectedPrefix: string, ignoreCase: int)
    _cleo_tester_increment_assert()
    _assert_ptr(actual)
    _assert_ptr(expectedPrefix)
    if
        not is_text_prefix {text} actual {prefix} expectedPrefix {ignoreCase} ignoreCase
    then
        _cleo_tester_fail()
        trace "`~g~~h~~h~%s~s~` prefix expected~n~`~r~~h~~h~%s~s~` text occured" expectedPrefix actual
        breakpoint
        terminate_this_custom_script
    end
end

/// checks if string ends with suffix, otherwise stops the test execution
function assert_suffix(actual: string, expectedSuffix: string, ignoreCase: int)
    _cleo_tester_increment_assert()
    _assert_ptr(actual)
    _assert_ptr(expectedSuffix)
    if
        not is_text_suffix {text} actual {prefix} expectedSuffix {ignoreCase} ignoreCase
    then
        _cleo_tester_fail()
        trace "`~g~~h~~h~%s~s~` suffix expected~n~`~r~~h~~h~%s~s~` text occured" expectedSuffix actual
        breakpoint
        terminate_this_custom_script
    end
end

/// Runs the code at `label` in a child thread of this script and asserts that CLEO suspended it
function assert_suspend(label: int)
    int child = 0
    if child = CreateStoppedScript(label)
    then
        if CLEO_IsValidScriptPtr(child)
        then
            // a suspended script is not reported as running by the SDK export,
            // but stays a valid script known to CLEO (unlike a terminated one)
            CLEO_IsScriptRunning(child)
            assert_result_false()

            // suspended scripts must be skipped every frame: nothing past the suspending
            // command runs (the labels end with an unreachable assert(false) / termination)
            wait {time} 0
            CLEO_IsValidScriptPtr(child)
            assert_result_true()
            CLEO_IsScriptRunning(child)
            assert_result_false()

            // CLEO never removes a parked script on its own, but it can still be terminated
            terminate_script {address} child
            wait {time} 0
            CLEO_IsValidScriptPtr(child)
            assert_result_false()
            CLEO_IsScriptRunning(child)
            assert_result_false()
        else
            trace "~r~assert_suspend: the code at this label did not suspend"
            assert(false)
        end
    else
        trace "~r~assert_suspend: can't create a child thread for the label"
        assert(false)
    end
end

/// checks if the code at `label` suspends and CLEO logs `msg`
function assert_suspend_msg(label: int, msg: string)
    int lineCounter = CreateLineCounter(msg)
    assert_suspend(label)
    assert_line_added(lineCounter)
end

function assert_file_contains(logFile: string, logCopy: string, find_string: string)
    int f
    copy_file {fileName} logFile {newFileName} logCopy

    if f = open_file logCopy "rb"
    then

        int size = get_file_size f
        int source = allocate_memory size

        if read_block_from_file f size source
        then
            int p = strstr(source, find_string)
            close_file f
            free_memory source
            assert_ptr(p)
        else
            close_file f
            free_memory source
            trace "Error: can't read file %s" logCopy
            assert(false) // fail
        end
    else
        trace "Error: can't open file %s" logCopy
        assert(false) // fail
    end

    /// Finds the first occurrence of a substring in a string and returns a pointer to it
    function strstr<cdecl, 0x822650>(str: string, substr: string): string
end

/// checks if cleo.log contains specified string, otherwise stops the test execution
function assert_cleo_log(find_string: string)
    const LOG_FILE = "root:\cleo.log"
    const LOG_FILE2 = "root:\cleo_copy.log"
    assert_file_contains(LOG_FILE, LOG_FILE2, find_string)
end

/// Asserts the log line occurred once more since CreateLineCounter
function assert_line_added(watcher: int)
    int expected = read_memory_with_offset {address} watcher {offset} 0 {size} 4
    expected++
    int message = watcher + 8
    int actual = _count_trace_lines(message)
    assert_eq(actual, expected)
end

/// Asserts the log line did not occur since CreateLineCounter
function assert_line_not_added(watcher: int)
    int expected = read_memory_with_offset {address} watcher {offset} 0 {size} 4
    int message = watcher + 8
    int actual = _count_trace_lines(message)
    assert_eq(actual, expected)
end

function _cleo_tester_fail
    _cleo_tester_restore_strict()
    int test_index = _cleo_tester_read_var(VAR_TEST_INDEX)
    int test_name = get_label_pointer @_cleo_tester_spec_name
    int assert_index = _cleo_tester_read_var(VAR_ASSERT_INDEX)
    trace "~r~~h~~h~Test #%d ~p~~h~Assert #%d~r~~h~~h~ FAILED!" test_index assert_index
end

function _cleo_tester_increment_assert
    int index = _cleo_tester_read_var(VAR_ASSERT_INDEX)
    index++
    _cleo_tester_write_var(VAR_ASSERT_INDEX, index)
end

/// checks if value is a valid pointer, otherwise stops the test execution. does not increment assert count
function _assert_ptr(ptr: int)
    if
        ptr <= 0x10000 // possibly valid pointer
    then
        _cleo_tester_fail()
        trace "%08X is not valid pointer" ptr
        breakpoint
        terminate_this_custom_script
    end
end

:_cleo_asserts_skip_fns
