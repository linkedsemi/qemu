# Functional tests that boot Linux on the Linkedsemi CMU910PIX
# (linkedsemi_c) machine and exercise the modelled devices: the RTC through
# the vendor rtc-ls2010 driver, and the USB 2.0 / USB 3.0 host controllers
# through the in-tree xhci-plat driver.
#
# Copyright (c) 2026 Linkedsemi. All rights reserved.
#
# This work is licensed under the terms of the GNU GPL, version 2 or
# later.  See the COPYING file in the top-level directory.

import asyncio
import os

from avocado_qemu import QemuSystemTest
from avocado_qemu import wait_for_console_pattern
from avocado_qemu import exec_command_and_wait_for_pattern

FW_ENV = 'LEDSEMI_FW_DIR'
FW_FILES = ('fw_dynamic.bin', 'Image', 'busybox.cpio', 'zero_stage_boot.bin')
BOOT_PATTERN = 'Run /init as init process'
SHELL_PATTERN = '~ #'

# Size of the raw images used to back the emulated USB sticks
USB_STICK_SIZE = 16 * 1024 * 1024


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

    def boot_linux(self, extra_args=(), enable_qmp=False):
        """
        Boot firmware + kernel + initramfs and wait for the shell prompt.

        The machine and CPU come from the :avocado: tags of the test class,
        '-display none -vga none' is added by QEMUMachine and
        '-serial chardev:console' by set_console() (UART12 is serial_hd(0) on
        this machine).

        QMP is disabled unless a test needs to hotplug devices: it is the only
        user of the asyncio event loop that QEMUMonitorProtocol requires, so
        the other tests stay free of it.
        """
        if enable_qmp:
            # qemu.qmp's QEMUMonitorProtocol still calls
            # asyncio.get_event_loop(), which Python 3.14 no longer creates
            # implicitly; install a loop before asking for a QMP monitor.
            try:
                asyncio.get_event_loop()
            except RuntimeError:
                asyncio.set_event_loop(asyncio.new_event_loop())
        self.vm.set_qmp_monitor(enabled=enable_qmp)
        self.vm.set_console()
        self.vm.add_args('-smp', '4', '-m', '4G',
                         '-bios', self.fw['fw_dynamic.bin'],
                         '-kernel', self.fw['Image'],
                         '-initrd', self.fw['busybox.cpio'],
                         '-append', 'root=/dev/ram rdinit=/init',
                         '-device', 'loader,file=%s,addr=0x00c03f8000'
                                    % self.fw['zero_stage_boot.bin'])
        self.vm.add_args(*extra_args)
        self.vm.launch()
        wait_for_console_pattern(self, BOOT_PATTERN)
        wait_for_console_pattern(self, SHELL_PATTERN)

    def make_usb_image(self, name, size=USB_STICK_SIZE):
        """
        Create an empty raw image to back a USB mass storage device.

        The guest formats it itself (busybox provides mkfs.vfat), so the test
        does not depend on host-side dosfstools.
        """
        path = os.path.join(self.workdir, name)
        with open(path, 'wb') as img:
            img.truncate(size)
        return path


def wait_for_usb_blockdev(test, dev, present):
    """
    Wait in the guest until @dev appears (or goes away), then assert it.

    USB enumeration finishes a few seconds after the shell prompt and
    device_del is asynchronous, so poll inside the guest instead of guessing
    a delay here.  The marker is built from a shell variable so that it does
    not match the echo of the command line.
    """
    cond = '[ -b %s ]' % dev if present else '[ ! -b %s ]' % dev
    marker = 'USB-PRESENT' if present else 'USB-GONE'
    cmd = ('R=%s; F=USB-TIMEOUT; i=0; while ! %s && [ $i -lt 300 ]; do '
           'i=$((i + 1)); sleep 0.1; done; '
           'if %s; then echo "RESULT-$R"; else echo "RESULT-$F"; fi'
           % (marker, cond, cond))
    exec_command_and_wait_for_pattern(test, cmd, 'RESULT-' + marker,
                                      'RESULT-USB-TIMEOUT')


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


class LinkedsemiUsb(LinkedsemiMachine):
    """
    USB host controllers: two DWC_usb3 cores in USB 3.0 configuration (one
    SuperSpeed port each) and two in USB 2.0-only mode.

    The machine describes all four as "generic-xhci" nodes, so the vendor
    kernel drives them through the in-tree xhci-plat driver; the register level
    details are covered by tests/qtest/linkedsemi-usb-test.c.

    :avocado: tags=accel:tcg
    :avocado: tags=arch:riscv64
    :avocado: tags=machine:linkedsemi_c
    :avocado: tags=cpu:c908v
    :avocado: tags=os:linux
    """

    def test_usb_storage(self):
        """
        A usb-storage device enumerates as a SCSI disk and survives a
        format/mount/write/unmount/remount cycle.
        """
        img = self.make_usb_image('usbstick.img')
        self.boot_linux(extra_args=(
            '-drive', 'if=none,file=%s,format=raw,id=usbstick' % img,
            '-device', 'usb-storage,drive=usbstick'))

        # All four controllers must have probed and registered a root hub; the
        # USB 3.0 pair adds a SuperSpeed root hub each, so six buses in total.
        hosts_cmd = (
            'R=USB-HOSTS; F=USB-NOHOST; C=0; '
            'for a in 94000000 94100000 94200000 94280000; do '
            'dmesg | grep -q "io mem 0x$a" && C=$((C + 1)); done; '
            'H=$(ls /sys/bus/usb/devices | grep -c "^usb"); '
            'if [ "$C" -eq 4 ] && [ "$H" -eq 6 ]; then echo "RESULT-$R"; '
            'else echo "RESULT-$F"; fi')
        exec_command_and_wait_for_pattern(self, hosts_cmd, 'RESULT-USB-HOSTS',
                                          'RESULT-USB-NOHOST')

        # The mass storage class driver picked the stick up...
        wait_for_usb_blockdev(self, '/dev/sda', True)
        msc_cmd = (
            'R=USB-MSC; F=USB-NOMSC; '
            'if dmesg | grep -q '
            '"usb-storage.*USB Mass Storage device detected";'
            ' then echo "RESULT-$R"; else echo "RESULT-$F"; fi')
        exec_command_and_wait_for_pattern(self, msc_cmd, 'RESULT-USB-MSC',
                                          'RESULT-USB-NOMSC')

        # ...and a FAT filesystem written through it survives a remount.
        rw_cmd = (
            'R=USB-RW; F=USB-RWFAIL; mkdir -p /mnt; '
            'if mkfs.vfat /dev/sda >/dev/null 2>&1 && mount /dev/sda /mnt'
            ' && echo usb-roundtrip > /mnt/probe.txt && sync'
            ' && umount /mnt && mount /dev/sda /mnt'
            ' && [ "$(cat /mnt/probe.txt)" = usb-roundtrip ]; then '
            'umount /mnt; echo "RESULT-$R"; else echo "RESULT-$F"; fi')
        exec_command_and_wait_for_pattern(self, rw_cmd, 'RESULT-USB-RW',
                                          'RESULT-USB-RWFAIL')

        # The payload really travelled through the emulated xHCI DMA path into
        # the backing file.
        with open(img, 'rb') as f:
            self.assertIn(b'usb-roundtrip', f.read())

    def test_usb3_superspeed(self):
        """
        The USB 3.0 pair exposes one SuperSpeed port each.

        Attaching the stick to the SS port of the first USB 3.0 controller must
        enumerate it at 5000 Mb/s (QEMU's usb-storage advertises SuperSpeed in
        its descriptors), and a FAT round-trip must still work.
        """
        img = self.make_usb_image('ssstick.img')
        self.boot_linux(extra_args=(
            '-drive', 'if=none,file=%s,format=raw,id=ssstick' % img,
            # usb-bus.0 is the first controller in linkedsemi_c_usbs[], i.e.
            # usb300 @ 0x9400_0000; its SS port is port 3, claimed first when
            # the device is attached without a port= override.
            '-device', 'usb-storage,drive=ssstick,bus=usb-bus.0'))

        # Only the USB 2.0-only cores report an empty USB3 root hub.
        layout_cmd = (
            'R=USB3-LAYOUT; F=USB3-NOLAYOUT; '
            'SS=$(cat /sys/bus/usb/devices/usb*/speed | grep -c "^5000$"); '
            'E=$(dmesg | grep -c "USB3 root hub has no ports"); '
            'if [ "$SS" -eq 2 ] && [ "$E" -eq 2 ]; then echo "RESULT-$R"; '
            'else echo "RESULT-$F"; fi')
        exec_command_and_wait_for_pattern(self, layout_cmd,
                                          'RESULT-USB3-LAYOUT',
                                          'RESULT-USB3-NOLAYOUT')

        # The stick itself must sit on the SuperSpeed port.
        wait_for_usb_blockdev(self, '/dev/sda', True)
        speed_cmd = (
            'R=USB3-SPEED; F=USB3-SLOW; '
            'S=$(for d in /sys/bus/usb/devices/*-*; do '
            '[ -f "$d/speed" ] && cat "$d/speed"; done | grep -c "^5000$"); '
            'if [ "$S" -eq 1 ]; then echo "RESULT-$R"; '
            'else echo "RESULT-$F"; fi')
        exec_command_and_wait_for_pattern(self, speed_cmd, 'RESULT-USB3-SPEED',
                                          'RESULT-USB3-SLOW')

        rw_cmd = (
            'R=USB3-RW; F=USB3-RWFAIL; mkdir -p /mnt; '
            'if mkfs.vfat /dev/sda >/dev/null 2>&1 && mount /dev/sda /mnt'
            ' && echo ss-roundtrip > /mnt/probe.txt && sync'
            ' && umount /mnt && mount /dev/sda /mnt'
            ' && [ "$(cat /mnt/probe.txt)" = ss-roundtrip ]; then '
            'umount /mnt; echo "RESULT-$R"; else echo "RESULT-$F"; fi')
        exec_command_and_wait_for_pattern(self, rw_cmd, 'RESULT-USB3-RW',
                                          'RESULT-USB3-RWFAIL')

        with open(img, 'rb') as f:
            self.assertIn(b'ss-roundtrip', f.read())

    def test_usb_hotplug(self):
        """
        A usb-storage device hotplugged through QMP becomes /dev/sda and
        disappears again when it is unplugged.
        """
        img = self.make_usb_image('hotstick.img', 8 * 1024 * 1024)
        self.boot_linux(enable_qmp=True, extra_args=(
            '-drive', 'if=none,file=%s,format=raw,id=hotstick' % img))

        # The port starts empty.
        wait_for_usb_blockdev(self, '/dev/sda', False)

        self.vm.cmd('device_add', driver='usb-storage', id='usbdisk0',
                    drive='hotstick')
        wait_for_usb_blockdev(self, '/dev/sda', True)

        # 8 MiB / 512 bytes = 16384 sectors, i.e. the image above and not
        # some other drive.
        size_cmd = (
            'R=USB-SIZE; F=USB-SIZEFAIL; '
            'if [ "$(cat /sys/block/sda/size)" = 16384 ]; then '
            'echo "RESULT-$R"; else echo "RESULT-$F"; fi')
        exec_command_and_wait_for_pattern(self, size_cmd, 'RESULT-USB-SIZE',
                                          'RESULT-USB-SIZEFAIL')

        self.vm.cmd('device_del', id='usbdisk0')
        wait_for_usb_blockdev(self, '/dev/sda', False)
