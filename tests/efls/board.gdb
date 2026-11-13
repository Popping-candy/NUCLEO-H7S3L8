set confirm off
set remotetimeout 10
if eflsTestStart != 0
    echo Test start flag was already set\n
    detach
    quit 1
end
hbreak *EflsTest_Done
set variable eflsTestStart = 1
continue
printf "SystemCoreClock=%u\n", SystemCoreClock
p eflsTest
set $flash_cr = *(unsigned int *)0x52002010
set $flash_sr = *(unsigned int *)0x52002014
printf "FLASH_CR=0x%x FLASH_SR=0x%x\n", $flash_cr, $flash_sr
set $passed = eflsTest.checks > 0 && eflsTest.failureLine == 0 && eflsTest.backupStatus == 0 && eflsTest.restoreStatus == 0 && ($flash_cr & 1) == 1 && ($flash_sr & 0x4d) == 0
detach
if !$passed
    quit 1
end
