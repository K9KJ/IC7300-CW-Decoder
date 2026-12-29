# Installing

**Stop and think first.** Read this whole page before you start. If you depend on this radio, wait until more people have tested it.

## What you are risking

- **A bad install may be permanent.** Going back to Icom's firmware needs a menu that still opens. No other recovery method is known, and Icom has not been asked whether it can repair a radio in this state.
- **It has run on one radio.** That was a US model with Main CPU 1.42, Front CPU 1.01, DSP Program 1.07, DSP Data 1.00 and FPGA 1.13. Other regions and versions are untested.
- **Your warranty and support from Icom may be affected.**
- **Transmitting on the air has not been tested.** The test radio was kept at RF power 0 with a dummy load.
- The modified firmware still reports version 1.42. The DECODE icon is how you tell them apart.

## Before you start

- [ ] Your radio is an original IC-7300, **not** an IC-7300MK2, and already runs Icom's 1.42.
- [ ] Settings are saved: MENU > SET > SD Card > Save Setting.
- [ ] You have a **second SD card with Icom's unmodified 1.42**. This is your way back.
- [ ] The power supply is steady. Losing power during an update can disable the radio.
- [ ] A dummy load is connected and RF power is at 0.

## Install

1. Copy `7300_142_cw.dat`, from the patch tool or your own build, to the `IC-7300` folder on an SD card formatted by the radio. Name it `7300_142.dat`.
2. Check the copy on the card. On Windows, use your card's drive letter in place of E:

   ```powershell
   Get-FileHash E:\IC-7300\7300_142.dat
   ```

   On Linux, use `sha256sum`. The result must be this, in upper or lower case:

       4d24823ea1f8e833ed74a83c50ca4ae5a9a9497ec2327b5b591c123bbf767b1f

3. On the radio, use MENU > SET > SD Card > Firmware Update.
4. Do not touch the power or the card until the frequency screen returns. It took about 10 seconds on the test radio. Allow longer.
5. Take the card out. Check that MENU, touch, EXIT and the dial all work.
6. Open MENU > page 2 > DECODE, then press MENU and check that it opens. Close the panel and check again.

## Going back to Icom's firmware

Use the card with the unmodified 1.42 and repeat the update. The DECODE icon disappears.

This worked on the test radio with an earlier build. With the current build it has been tested only in the emulator.

## If the buttons stop working

This happened with an early build and has not been seen since the fix.

1. **Never do this during an update.**
2. Remove the DC power cable **and** the USB cable. The power button alone is not enough.
3. Wait 5 minutes, then reconnect DC only and start the radio.
4. If MENU opens, go back to Icom's firmware and please open an issue.

All Reset did not help, and it erases your settings and memories.
