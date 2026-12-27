set confirm off
set remotetimeout 10
if testStart != 0
    detach
    quit 1
end
hbreak *Det_Halt
set variable testStart = 1
continue
p report.failure
p hookCount
p events[0]
p events[1]
set $passed = $pc == (unsigned int)Det_Halt && report.failure == 0 && hookCount == 1 && events[0].module == 15 && events[0].api == 3 && events[0].error == 1 && events[1].module == 21
detach
if !$passed
    quit 1
end
