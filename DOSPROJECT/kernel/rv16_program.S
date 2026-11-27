.section .rodata.rv16_program,"a"
.global rv16_program_start
.global rv16_program_end
rv16_program_start:
.incbin "../src/program.mif"
rv16_program_end:
