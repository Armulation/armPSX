/* The kanji font (font/README.md), where the retail one is: its second part 0x3d68 bytes on. */
	.section .font, "a", @progbits
font:
	.incbin "font/font1.raw"
	.org 0x3d68
	.incbin "font/font2.raw"
