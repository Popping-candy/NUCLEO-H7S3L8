set confirm off
set remotetimeout 10
if testStart != 0 || passed != 0
    detach
    quit 1
end
hbreak *Test_Done
set variable testStart = 1
continue
p/x snapshot
p negatives
p passed
set $ok = passed == 1 && negatives == 12 && $pc == (unsigned int)Test_Done
detach
if !$ok
    quit 1
end
