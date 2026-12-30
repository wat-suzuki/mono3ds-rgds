[English](README.md) | [日本語](README.ja.md)

# mono3DS RGDS

Unofficial custom firmware for the original RG DS. It uses a lightweight build of Azahar to see how well 3DS games run on the RG DS's two 640×480 screens. This is a hobby experiment with little practical use.

## Features

- Bootable SD card image for the original RG DS (planned).
- Dual-screen 3DS output through Azahar.
- In-game menu, screenshots, brightness adjustment, and fast-forward.

Supported game formats are limited to those supported by Azahar.

## What guides our tuning

**We want games to run at their intended pace and characters to move naturally as you play.**

Aggressive frame skipping can bring game time up to real time while making a character’s movements jump from one pose to the next. That can make it harder to time an attack. We ruled out frame skipping that made motion look unnatural, along with tweaks that improved only the speed readout.

Demanding scenes can still slow down. We replay the same scenes on RG DS hardware to bring them closer to their intended pace while preserving visual detail and smooth motion.

## Installation

1. Download `mono3ds-rgds.img.zip` from [Releases](../../releases) once it is available.
2. Use an image-writing tool such as Rufus or balenaEtcher to write `mono3ds-rgds.img.zip` to an SD card. This erases the card's existing contents.
3. Insert the SD card into the RG DS and power it on.
4. Once the initial setup finishes, an on-screen message will appear. Press the power button to shut down the device.
5. Mount the MONODS drive on your PC and place your game images into the games/ folder. Any 3DS game format supported by Azahar can be used.
6. Insert the SD card back into the RG DS and power it on.

## Controls

Basic controls follow `monods-rgds`. Press **MENU** to open the in-game menu. Press **MENU** again to open the system menu.

| Feature | Action |
| :--- | :--- |
| Save a screenshot | `MENU + A` |
| Adjust brightness | `MENU + R1 / L1` |
| Fast-forward | Hold `BACK` |

Dot-by-Dot (pixel-perfect) display is unimplemented. The hotkeys for switching display modes, toggling the screen grid, and swapping screens have been omitted.

## Credits & Acknowledgments

- **Azahar** (Modified): Used as the core 3DS emulator, with custom modifications and optimizations tailored for the Anbernic RG DS (RK3568 / Mali-G52) dual-screen hardware.
- **malisx2** (Bundled): Bundled and utilized as the Vulkan user-space driver for Mali-G52.
- **DedicatedOS** (Distant Ancestor / Architectural Inspiration): Inspired the core concept of a single-purpose, launcher-less dedicated OS architecture. While the current OS implementation has been rebuilt from scratch for the RG DS, it owes its foundational design philosophy to DedicatedOS.

