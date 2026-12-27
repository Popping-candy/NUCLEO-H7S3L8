set confirm off
set remotetimeout 10
if testStart != 0
    detach
    quit 1
end
hbreak *Test_Done
set variable testStart = 1
continue
p report
p/x report.id
p/x report.phy
p/x SystemCoreClock
x/wx 0x5800053c
x/wx 0x58024548
if report.failure != 0
    x/6wx 0x40028000
    x/3wx 0x40029000
    x/14wx 0x40029100
    x/9wx 0x40029140
    x/8wx 0x4000a010
    x/6wx 0x4000a040
    x/6wx 0x4000a0c0
    x/2wx 0x40028200
    x/14wx 0x40001800
    x/wx 0x4000185c
    x/12wx 0x40000400
    x/wx 0x40022030
    p/x report.probeAdc
    x/5wx 0x40022000
    x/wx 0x40022308
    x/6wx 0x42003000
    x/7wx 0x40005400
    p/x spiFailure
    p events[(sequence - 1) % 16]
    x/wx 0x58024454
end
set $passed = report.checks > 0 && report.failure == 0 && $pc == (unsigned int)Test_Done
detach
if !$passed
    quit 1
end
