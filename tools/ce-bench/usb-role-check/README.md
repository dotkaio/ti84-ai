# TI-84 Plus CE USB cable check

USBTEST reads the calculator's USB role and shows device attach and enable events. It uses the same CE USB library and host reset call as TIAICE. It does not send serial commands or run the camera or Wi-Fi.

Build with the CE C toolchain using `make` in this directory. Send `bin/USBTEST.8xp` to RAM. The calculator needs LibLoad, GRAPHX, and USBDRVCE. On the regular CE running OS 5.1.5, launch `Asm(prgmUSBTEST)`. CLEAR exits.

1. Disconnect the calculator from the computer. Start USBTEST and record the two role lines with the port empty.
2. Plug the black adapter into the TI with its far end empty. Record both lines again. A normal Mini-A host adapter grounds the ID pin. The library reports the A plug separately from the controller's HOST or DEVICE role.
3. For a peripheral check, disconnect the XIAO from the computer and any other power source before connecting it through the data cable. Record the peripheral state, attach and enable counts, and any power event. Stop and unplug if an overcurrent or VBUS fault is reported.

The screen reports controller state. It does not measure voltage, prove a port's current capacity, identify an unpowered peripheral, or confirm a camera frame. An enabled device has reached the USB enable event. TIAICE checks the serial connection separately.
