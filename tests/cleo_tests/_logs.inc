jump @_cleo_log_skip_fns

:_cleo_log_counters_head
hex
    00(4)
end

/// Creates a line counter: stores `find_string` and its current occurrence count in cleo.log
/// Line counters are tracked per spec and freed automatically when the spec finishes
/// Example spec:
/// {$CLEO .s}
/// {$INCLUDE_ONCE ../cleo_tester.inc}
///
/// script_name 'example'
/// test("example (line counter)", tests)
/// terminate_this_custom_script
///
/// function tests
///     it("should count a new trace line", test1)
///     return
///
///     function test1
///         int lineCounter = CreateLineCounter("Some expected log line")
///         trace "Some expected log line"
///         assert_line_added(lineCounter)
///     end
/// end
function CreateLineCounter(find_string: string): int
    int lineCounter = allocate_memory 264 // baseline count + next pointer + up to 256 bytes message
    int count = _count_trace_lines(find_string)
    write_memory_with_offset {address} lineCounter {offset} 0 {size} 4 {value} count
    int head = _cleo_log_get_counters()
    write_memory_with_offset {address} lineCounter {offset} 4 {size} 4 {value} head
    _cleo_log_set_counters(lineCounter)
    int message = lineCounter + 8
    string_format {result} message {format} "%s" {args} find_string
    return lineCounter
end

/// counts occurrences of `find_string` in cleo.log
function _count_trace_lines(find_string: string): int
    int f
    const CLEO_LOG_FILE = "root:\cleo.log"
    const CLEO_LOG_COPY = "root:\cleo_copy.log"

    copy_file {fileName} CLEO_LOG_FILE {newFileName} CLEO_LOG_COPY

    if f = open_file CLEO_LOG_COPY "rb"
    then
        int size = get_file_size f
        int bufSize = size + 1
        int source = allocate_memory bufSize

        if read_block_from_file f size source
        then
            write_memory_with_offset {address} source {offset} size {size} 1 {value} 0
            close_file f

            int count = 0
            int cursor = source
            int found = strstr(cursor, find_string)
            while found <> 0
                count++
                cursor = found + 1
                found = strstr(cursor, find_string)
            end

            free_memory source
            return count
        else
            close_file f
            free_memory source
            trace "Error: can't read file %s" CLEO_LOG_COPY
            assert(false) // fail
        end
    else
        trace "Error: can't open file %s" CLEO_LOG_COPY
        assert(false) // fail
    end

    return 0

    /// Finds the first occurrence of a substring in a string and returns a pointer to it
    function strstr<cdecl, 0x822650>(str: string, substr: string): string
end

function _cleo_log_get_counters(): int
    int headPtr = get_label_pointer @_cleo_log_counters_head
    int head = read_memory_with_offset {address} headPtr {offset} 0 {size} 4
    return head
end

function _cleo_log_set_counters(value: int)
    int headPtr = get_label_pointer @_cleo_log_counters_head
    write_memory_with_offset {address} headPtr {offset} 0 {size} 4 {value} value
end

/// Frees all line counters tracked for the current spec
function _cleo_log_free_counter()
    int lineCounter = _cleo_log_get_counters()
    int next = 0
    _cleo_log_set_counters(0)
    while lineCounter <> 0
        next = read_memory_with_offset {address} lineCounter {offset} 4 {size} 4
        free_memory {address} lineCounter
        lineCounter = next
    end
end

:_cleo_log_skip_fns
