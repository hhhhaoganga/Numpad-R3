/* Preserve the reset request in SRAM across NRST/SYSRESETREQ. Keep it
   outside of .bss and before _end so neither startup nor sbrk touches it. */
SECTIONS {
  .retained (NOLOAD) : ALIGN(4) { KEEP(*(.retained)) }
} INSERT AFTER .bss;
