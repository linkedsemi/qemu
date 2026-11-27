# Functional test that boots Linux on the Linkedsemi CMU910PIX (linkedsemi_c)
# machine and exercises the RTC through the vendor rtc-ls2010 driver.
#
# Copyright (c) 2026 Linkedsemi. All rights reserved.
#
# This work is licensed under the terms of the GNU GPL, version 2 or
# later.  See the COPYING file in the top-level directory.

import os

from avocado_qemu import QemuSystemTest
from avocado_qemu import wait_for_console_pattern
from avocado_qemu import exec_command_and_wait_for_pattern

FW_ENV = 'LEDSEMI_FW_DIR'
FW_FILES = ('fw_dynamic.bin', 'Image', 'busybox.cpio', 'zero_stage_boot.bin')
BOOT_PATTERN = 'Run /init as init process'
SHELL_PATTERN = '~ #'


class LinkedsemiMachine(QemuSystemTest):
    """
    Base class: boots Linux (OpenSBI + kernel + initramfs) on linkedsemi_c.

    The vendor firmware is not redistributable, so it is taken from
    $LEDSEMI_FW_DIR (default ~/qemu-dev/firm); the test is skipped when it is
    not available.

    Subclasses must declare the ``:avocado: tags=`` themselves (avocado only
    reads the docstring of the class that defines the test) -- see
    LinkedsemiRtc below.
    """

    timeout = 300

    def setUp(self):
        super().setUp()
        fw_dir = os.environ.get(FW_ENV, os.path.expanduser('~/qemu-dev/firm'))
        missing = [f for f in FW_FILES
                   if not os.path.exists(os.path.join(fw_dir, f))]
        if missing:
            self.cancel('%s: missing %s (set %s to the firmware directory)'
                        % (fw_dir, ', '.join(missing), FW_ENV))
        self.fw = {f: os.path.join(fw_dir, f) for f in FW_FILES}

    def boot_linux(self):
        """
        Boot firmware + kernel + initramfs and wait for the shell prompt.

        The machine and CPU come from the :avocado: tags of the test class,
        '-display none -vga none' is added by QEMUMachine and
        '-serial chardev:console' by set_console() (UART12 is serial_hd(0) on
        this machine).

        QMP is not needed here, and disabling it also keeps the test free of
        the asyncio event loop that QEMUMonitorProtocol requires.
        """
        self.vm.set_qmp_monitor(enabled=False)
        self.vm.set_console()
        self.vm.add_args('-smp', '4', '-m', '4G',
                         '-bios', self.fw['fw_dynamic.bin'],
                         '-kernel', self.fw['Image'],
                         '-initrd', self.fw['busybox.cpio'],
                         '-append', 'root=/dev/ram rdinit=/init',
                         '-device', 'loader,file=%s,addr=0x00c03f8000'
                                    % self.fw['zero_stage_boot.bin'])
        self.vm.launch()
        wait_for_console_pattern(self, BOOT_PATTERN)
        wait_for_console_pattern(self, SHELL_PATTERN)


class LinkedsemiRtc(LinkedsemiMachine):
    """
    RTC through the vendor driver: hwclock read, write and write-again.

    :avocado: tags=accel:tcg
    :avocado: tags=arch:riscv64
    :avocado: tags=machine:linkedsemi_c
    :avocado: tags=cpu:c908v
    :avocado: tags=os:linux
    """

    def test_rtc_hwclock(self):
        self.boot_linux()

        # hctosys already read the RTC at boot; do it again from user space.
        # 'Invalid argument' is what hwclock prints when RTC_RD_TIME fails.
        exec_command_and_wait_for_pattern(self, 'hwclock -r',
                                          '0.000000 seconds',
                                          'Invalid argument')

        # Write a known time, then read it back (SET_TGGL load).
        exec_command_and_wait_for_pattern(
            self,
            'date -s "2030-12-31 23:59:40" && hwclock -w && hwclock -r',
            '2030-12-31 23:59:4', 'Invalid argument')

        # A second write must also take effect: SET_TGGL is a write-1 trigger,
        # self-clearing pulse and the driver never clears it explicitly.
        exec_command_and_wait_for_pattern(
            self,
            'date -s "2026-11-26 03:00:00" && hwclock -w && hwclock -r',
            '2026-11-26 03:00:0', 'Invalid argument')

    def test_rtc_alarm(self):
        """
        Alarm through the RTC class (rtc-ls2010 with alarm support).

        Arming an alarm must be visible in the sysfs/proc interface (epoch in
        wakealarm, "alarm_IRQ: yes"), and once the target time has passed the
        driver's interrupt handler must have consumed it (wakealarm empty and
        "alarm_IRQ: no" again).  The register level details (INTR bit, PLIC
        line) are covered by tests/qtest/linkedsemi-rtc-test.c.

        The markers are built from shell variables so that they do not appear
        in the echo of the command line itself.
        """
        self.boot_linux()

        arm_cmd = ('echo 0 > /sys/class/rtc/rtc0/wakealarm; '
                   'echo +6 > /sys/class/rtc/rtc0/wakealarm; '
                   'W=$(cat /sys/class/rtc/rtc0/wakealarm); '
                   'D=$((W - $(date +%s))); '
                   'OK=ARMED; BAD=MISSED; '
                   'if [ -n "$W" ] && [ $D -ge 4 ] && [ $D -le 8 ] && '
                   'grep -q "alarm_IRQ.*yes" /proc/driver/rtc; '
                   'then echo "ALARM-$OK"; else echo "ALARM-$BAD"; fi')
        exec_command_and_wait_for_pattern(self, arm_cmd,
                                          'ALARM-ARMED', 'ALARM-MISSED')

        fire_cmd = ('sleep 9; W=$(cat /sys/class/rtc/rtc0/wakealarm); '
                    'OK=FIRED; BAD=MISSED; '
                    'if [ -z "$W" ] && '
                    '! grep -q "alarm_IRQ.*yes" /proc/driver/rtc; '
                    'then echo "ALARM-$OK"; else echo "ALARM-$BAD"; fi')
        exec_command_and_wait_for_pattern(self, fire_cmd,
                                          'ALARM-FIRED', 'ALARM-MISSED')
