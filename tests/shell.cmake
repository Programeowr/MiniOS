string(RANDOM LENGTH 12 ALPHABET abcdef0123456789 token)
set(storage ".minios-shell-${token}")
set(first "${WORK}/shell-${token}.txt")
set(second "${WORK}/shell-${token}-again.txt")
file(WRITE "${first}" [=[
scheduler set sjf
scheduler quantum 3
run factorial 100
go
mkdir /lab
cd /lab
touch item
write item persisted
mv item moved
cat moved
reset
pwd
load hello
run guest_shell
go
trace on
input t
go
trace off
input r
go
input q
go
shutdown
]=])
file(WRITE "${second}" "cat /lab/moved\n")
execute_process(COMMAND "${MINIOS}" --storage "${storage}"
    INPUT_FILE "${first}" OUTPUT_VARIABLE out ERROR_VARIABLE errors RESULT_VARIABLE result TIMEOUT 20)
execute_process(COMMAND "${MINIOS}" --storage "${storage}"
    INPUT_FILE "${second}" OUTPUT_VARIABLE restart ERROR_VARIABLE restart_errors RESULT_VARIABLE restarted TIMEOUT 20)
file(REMOVE "${first}" "${second}")
file(REMOVE_RECURSE "${PROJECT_ROOT}/${storage}")
if(NOT result EQUAL 0 OR NOT restarted EQUAL 0 OR NOT errors STREQUAL "" OR NOT restart_errors STREQUAL "")
    message(FATAL_ERROR "MiniOS failed to start or shut down\n${errors}\n${restart_errors}")
endif()
foreach(expected IN ITEMS "MiniOS> " "sjf, quantum 3" "120" "persisted" "Simulation reset" "invoked GET_TICKS" "Hello from MiniOS!")
    string(FIND "${out}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Missing expected output '${expected}'\n${out}")
    endif()
endforeach()
string(FIND "${restart}" "persisted" found)
if(found EQUAL -1 OR out MATCHES "Error ")
    message(FATAL_ERROR "Shell command or disk restart failed\n${out}\n${restart}")
endif()
