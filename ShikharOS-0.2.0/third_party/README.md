# Third-party components

The archive includes the boot files needed for an offline build. The OS source is in the kernel and user directories.

- [Limine 12.12.0](https://github.com/Limine-Bootloader/Limine/releases/tag/v12.12.0) provides the firmware loaders, El Torito images and the C source and embedded BIOS data for its host tool. The upstream binary archive was checked against the published SHA-256 value 112c67884dcd7c9d3c2305fa039776915ac1bd7d3eb971cb3e744ebb9218ad30. See limine/LICENSE and limine/3RDPARTY.md.
- [Limine protocol header](https://github.com/Limine-Bootloader/limine-protocol/tree/877c2d4c50e170575f8b8e7fbf7b8fa89b1dc157) is under 0BSD. See limine/PROTLICENSE. We request base revision 6.
- The display uses a printable ASCII coverage table generated from DejaVu Sans Mono. See FONT-LICENSE. Optional regeneration needs Pillow and the TTF file. Run the following from the source root.

~~~sh
python3 scripts/font.py /usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf
~~~

The bundled hashes detect changed dependency files. Independent verification still requires trusting the original release and comparing it to upstream. QEMU, the compiler and the emulated firmware packages are separate system dependencies.
