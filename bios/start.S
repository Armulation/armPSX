/* Copyright (c) 2026 Magnominus
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Reset, the kernel's vectors and its exception path. The exception handler and the low vectors keep
 * the retail BIOS's instruction layout, which games read and patch: as PCSX-Redux's OpenBIOS (MIT,
 * Copyright (c) 2019-2026 PCSX-Redux authors) documents and does it. */

	.set noreorder
	.set noat

/* The ROM: reset at 0xbfc00000, its header at 0x100, the boot exception vector at 0x180. */
	.section .reset, "ax", @progbits
	.global _reset
_reset:
	lui   $t0, %hi(romStart)
	addiu $t0, %lo(romStart)
	jr    $t0
	nop

	.section .romtext, "ax", @progbits
romStart:
	/* The memory controller as the retail BIOS sets it: expansion bases, delays, RAM size. */
	lui   $t0, 0xbf80
	li    $t1, 0x0013243f
	sw    $t1, 0x1010($t0)
	li    $t1, 0x00000b88
	sw    $t1, 0x1060($t0)
	li    $t1, 0x1f000000
	sw    $t1, 0x1000($t0)
	li    $t1, 0x1f802000
	sw    $t1, 0x1004($t0)
	li    $t1, 0x0013243f
	sw    $t1, 0x1008($t0)
	li    $t1, 0x00003022
	sw    $t1, 0x100c($t0)
	li    $t1, 0x200931e1
	sw    $t1, 0x1014($t0)
	li    $t1, 0x00020843
	sw    $t1, 0x1018($t0)
	li    $t1, 0x00070777
	sw    $t1, 0x101c($t0)
	li    $t1, 0x00031125
	sw    $t1, 0x1020($t0)
	li    $t1, 0x0001e988
	lui   $t0, 0xfffe
	sw    $t1, 0x0130($t0)
	mtc0  $zero, $7
	mtc0  $zero, $3
	mtc0  $zero, $5
	mtc0  $zero, $9
	mtc0  $zero, $11
	mtc0  $zero, $13
	lui   $t0, 0x0040
	mtc0  $t0, $12
	nop
	/* The kernel's RAM image copied in, its bss cleared, then on in RAM. */
	la    $t0, __ram_image
	la    $t1, __ram_start
	la    $t2, __ram_end
1:	lw    $t3, 0($t0)
	addiu $t0, 4
	sw    $t3, 0($t1)
	addiu $t1, 4
	bne   $t1, $t2, 1b
	nop
	la    $t1, __bss_start
	la    $t2, __bss_end
2:	sw    $zero, 0($t1)
	addiu $t1, 4
	sltu  $t3, $t1, $t2
	bnez  $t3, 2b
	nop
	/* (booting runs on the scratchpad, so all of RAM can be cleared before the game starts) */
	li    $sp, 0x1f8003f0
	la    $t0, bootMain
	jr    $t0
	nop

	.section .romheader, "a", @progbits
	/* 0xbfc00100: the kernel's date, then who made it. */
	.word 0x20261128
	.word 0x00000003
	.ascii "magPSX open BIOS (GPL-2.0-or-later)"
	.byte 0

	.section .bootvector, "ax", @progbits
	/* 0xbfc00180: an exception before the kernel's vectors are in place. */
1:	b     1b
	nop

	.section .romversion, "a", @progbits
	/* 0xbfc7ff32: the version string games read; the core sets the region letter. */
	.ascii "System ROM Version 4.1 12/16/97 A"
	.byte 0

/* The low vectors, copied to 0x80, 0xa0, 0xb0 and 0xc0. 0x80 must read lui/addiu $k0 with a zero
   upper half: games check the half-word at 0x86 and copy the vector up to its first zero word. */
	.section .vectors, "ax", @progbits
	.global vectorException, vectorA0, vectorB0, vectorC0
vectorException:
	lui   $k0, 0
	addiu $k0, $k0, %lo(exceptionHandler)
	jr    $k0
	nop
vectorA0:
	li    $t0, %lo(handlerA0)
	jr    $t0
	nop
	nop
vectorB0:
	li    $t0, %lo(handlerB0)
	jr    $t0
	nop
	nop
vectorC0:
	li    $t0, %lo(handlerC0)
	jr    $t0
	nop
	nop

handlerA0:
	la    $t0, tableA0
	sll   $t2, $t1, 2
	add   $t2, $t0
	lw    $t2, 0($t2)
	li    $t0, 0xa0
	jr    $t2
	nop
handlerB0:
	la    $t0, tableB0
	sll   $t2, $t1, 2
	add   $t2, $t0
	lw    $t2, 0($t2)
	li    $t0, 0xb0
	jr    $t2
	nop
handlerC0:
	la    $t0, tableC0
	sll   $t2, $t1, 2
	add   $t2, $t0
	lw    $t2, 0($t2)
	li    $t0, 0xc0
	jr    $t2
	nop

	/* (unused: some games write here through a null pointer) */
	.space 16
getCauseEPC:
	mfc0  $v0, $13
	mfc0  $v1, $14
	jr    $ra
	nop

	.section .handler, "ax", @progbits
	.global exceptionHandler, exceptionSlot1, exceptionSlot2
exceptionHandler:
	nop
	nop
	nop
	nop
	li    $k0, %lo(globals)
	lw    $k0, 8($k0)
	nop
	lw    $k0, 0($k0)
	nop
	addi  $k0, 8
	sw    $at, 0x04($k0)
	sw    $v0, 0x08($k0)
	sw    $v1, 0x0c($k0)
	sw    $ra, 0x7c($k0)
	jal   getCauseEPC
	nop
	/* An interrupt taken on a GTE command: the command already ran, so it is stepped over. */
	andi  $v0, 0x3c
	bnez  $v0, 1f
	nop
	lw    $v0, 0($v1)
	nop
	srl   $v0, 24
	andi  $v0, 0xfe
	li    $at, 0x4a
	bne   $v0, $at, 1f
	nop
	addi  $v1, 4
1:	sw    $v1, 0x80($k0)
	/* Slots drivers and games patch in early handlers (four instructions each). */
exceptionSlot1:
	nop
	nop
	nop
	nop
exceptionSlot2:
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	sw    $a0, 0x10($k0)
	sw    $a1, 0x14($k0)
	sw    $a2, 0x18($k0)
	sw    $a3, 0x1c($k0)
	mfc0  $a0, $12
	nop
	sw    $a0, 0x8c($k0)
	mfc0  $a1, $13
	nop
	sw    $a1, 0x90($k0)
	sw    $k1, 0x6c($k0)
	sw    $s0, 0x40($k0)
	sw    $s1, 0x44($k0)
	sw    $s2, 0x48($k0)
	sw    $s3, 0x4c($k0)
	sw    $s4, 0x50($k0)
	sw    $s5, 0x54($k0)
	sw    $s6, 0x58($k0)
	sw    $s7, 0x5c($k0)
	sw    $t0, 0x20($k0)
	sw    $t1, 0x24($k0)
	sw    $t2, 0x28($k0)
	sw    $t3, 0x2c($k0)
	sw    $t4, 0x30($k0)
	sw    $t5, 0x34($k0)
	sw    $t6, 0x38($k0)
	sw    $t7, 0x3c($k0)
	sw    $t8, 0x60($k0)
	sw    $t9, 0x64($k0)
	sw    $gp, 0x70($k0)
	sw    $sp, 0x74($k0)
	sw    $fp, 0x78($k0)
	mfhi  $a0
	nop
	sw    $a0, 0x84($k0)
	mflo  $a0
	nop
	sw    $a0, 0x88($k0)
	lui   $sp, %hi(exceptionStackTop)
	li    $s3, %lo(globals)
	lw    $sp, %lo(exceptionStackTop)($sp)
	lw    $s3, 0($s3)
	move  $fp, $sp
	/* Each priority's handlers: the verifier, then the handler with what it returned. */
	addi  $s4, $s3, 0x20
2:	lw    $s6, 0($s3)
	nop
	beqz  $s6, 4f
	nop
3:	lw    $s1, 8($s6)
	lw    $s0, 4($s6)
	beqz  $s1, 5f
	nop
	jalr  $s1
	nop
	beqz  $v0, 5f
	nop
	beqz  $s0, 5f
	move  $a0, $v0
	jalr  $s0
	nop
5:	lw    $s6, 0($s6)
	nop
	bnez  $s6, 3b
	nop
4:	addi  $s3, 8
	bne   $s4, $s3, 2b
	nop
	/* Nobody returned: on to the exit set (the default one returns from the exception). */
	li    $k0, %lo(globals)
	lw    $k0, 8($k0)
	lui   $a0, %hi(exceptionExit)
	lw    $k0, 0($k0)
	addiu $a0, %lo(exceptionExit)
	lw    $a0, 0($a0)
	li    $a1, 1
	addi  $k0, 8
	lw    $ra, 0x00($a0)
	lw    $gp, 0x2c($a0)
	lw    $sp, 0x04($a0)
	lw    $fp, 0x08($a0)
	lw    $s0, 0x0c($a0)
	lw    $s1, 0x10($a0)
	lw    $s2, 0x14($a0)
	lw    $s3, 0x18($a0)
	lw    $s4, 0x1c($a0)
	lw    $s5, 0x20($a0)
	lw    $s6, 0x24($a0)
	lw    $s7, 0x28($a0)
	move  $v0, $a1
	jr    $ra
	nop

	.global returnFromException
returnFromException:
	li    $k1, %lo(globals)
	lw    $k1, 8($k1)
	nop
	lw    $k1, 0($k1)
	nop
	lw    $v0, 0x90($k1)
	addiu $k1, 8
	mtlo  $v0
	lw    $v1, 0x84($k1)
	lw    $k0, 0x80($k1)
	mthi  $v1
	lw    $a1, 0x8c($k1)
	lw    $at, 0x04($k1)
	mtc0  $a1, $12
	lw    $v0, 0x08($k1)
	lw    $v1, 0x0c($k1)
	lw    $a0, 0x10($k1)
	lw    $a1, 0x14($k1)
	lw    $a2, 0x18($k1)
	lw    $a3, 0x1c($k1)
	lw    $t0, 0x20($k1)
	lw    $t1, 0x24($k1)
	lw    $t2, 0x28($k1)
	lw    $t3, 0x2c($k1)
	lw    $t4, 0x30($k1)
	lw    $t5, 0x34($k1)
	lw    $t6, 0x38($k1)
	lw    $t7, 0x3c($k1)
	lw    $s0, 0x40($k1)
	lw    $s1, 0x44($k1)
	lw    $s2, 0x48($k1)
	lw    $s3, 0x4c($k1)
	lw    $s4, 0x50($k1)
	lw    $s5, 0x54($k1)
	lw    $s6, 0x58($k1)
	lw    $s7, 0x5c($k1)
	lw    $t8, 0x60($k1)
	lw    $t9, 0x64($k1)
	lw    $gp, 0x70($k1)
	lw    $sp, 0x74($k1)
	lw    $fp, 0x78($k1)
	lw    $ra, 0x7c($k1)
	/* (k1 kept: some games' code assumes it survives interrupts) */
	lw    $k1, 0x6c($k1)
	jr    $k0
	rfe

	.section .text, "ax", @progbits
	/* InitPad (B0 12h) returns as games expect: v1 the second buffer, a0 its end, a1-a3 zero (some pass
	   on a3 without setting it). */
	.global initPadEntry
initPadEntry:
	addiu $sp, -32
	sw    $ra, 24($sp)
	sw    $a2, 16($sp)
	jal   initPad
	sw    $a3, 20($sp)
	lw    $v1, 16($sp)
	lw    $a0, 20($sp)
	lw    $ra, 24($sp)
	addu  $a0, $v1
	move  $a1, $zero
	move  $a2, $zero
	move  $a3, $zero
	jr    $ra
	addiu $sp, 32

	/* InitHeap (A0 39h) keeps a0 and a1: games pass them on to their next call. */
	.global initHeapEntry
initHeapEntry:
	addiu $sp, -32
	sw    $ra, 24($sp)
	sw    $a0, 16($sp)
	jal   initHeap
	sw    $a1, 20($sp)
	lw    $ra, 24($sp)
	lw    $a0, 16($sp)
	lw    $a1, 20($sp)
	jr    $ra
	addiu $sp, 32

	.global setjmp, longjmp
setjmp:
	sw    $ra, 0x00($a0)
	sw    $sp, 0x04($a0)
	sw    $fp, 0x08($a0)
	sw    $s0, 0x0c($a0)
	sw    $s1, 0x10($a0)
	sw    $s2, 0x14($a0)
	sw    $s3, 0x18($a0)
	sw    $s4, 0x1c($a0)
	sw    $s5, 0x20($a0)
	sw    $s6, 0x24($a0)
	sw    $s7, 0x28($a0)
	sw    $gp, 0x2c($a0)
	jr    $ra
	move  $v0, $zero
longjmp:
	lw    $ra, 0x00($a0)
	lw    $sp, 0x04($a0)
	lw    $fp, 0x08($a0)
	lw    $s0, 0x0c($a0)
	lw    $s1, 0x10($a0)
	lw    $s2, 0x14($a0)
	lw    $s3, 0x18($a0)
	lw    $s4, 0x1c($a0)
	lw    $s5, 0x20($a0)
	lw    $s6, 0x24($a0)
	lw    $s7, 0x28($a0)
	lw    $gp, 0x2c($a0)
	jr    $ra
	move  $v0, $a1

	.global enterCritical, leaveCritical
enterCritical:
	li    $a0, 1
	syscall
	jr    $ra
	nop
leaveCritical:
	li    $a0, 2
	syscall
	jr    $ra
	nop

	/* The instruction cache's tags cleared: run uncached (KSEG1), the cache isolated, with the
	   cache controller writing tags. */
	.global flushCache
flushCache:
	la    $t6, 1f
	lui   $t7, 0xa000
	or    $t6, $t6, $t7
	jr    $t6
	nop
1:	mfc0  $t0, $12
	mtc0  $zero, $12
	lui   $t5, 0xfffe
	li    $t2, 0x0001e90c
	sw    $t2, 0x0130($t5)
	li    $t1, 0x10000
	mtc0  $t1, $12
	li    $t3, 0
	li    $t4, 0x0f80
2:	sw    $zero, 0x00($t3)
	sw    $zero, 0x10($t3)
	sw    $zero, 0x20($t3)
	sw    $zero, 0x30($t3)
	sw    $zero, 0x40($t3)
	sw    $zero, 0x50($t3)
	sw    $zero, 0x60($t3)
	sw    $zero, 0x70($t3)
	bne   $t3, $t4, 2b
	addiu $t3, 0x80
	mtc0  $zero, $12
	addiu $t2, 0x7c
	sw    $t2, 0x0130($t5)
	mtc0  $t0, $12
	jr    $ra
	nop

	/* An executable run (A0 43h): the caller's registers kept in its header, its bss cleared, its
	   stack set when it has one; back here (1) if it returns. */
	/* The disc's program starts with s1-s7 zero (some keep what they find there); one a program runs
	   keeps the caller's. */
	.global bootExec, exec
bootExec:
	move  $s1, $zero
	move  $s2, $zero
	move  $s3, $zero
	move  $s4, $zero
	move  $s5, $zero
	move  $s6, $zero
	move  $s7, $zero
exec:
	sw    $s0, 0x38($a0)
	sw    $ra, 0x34($a0)
	sw    $sp, 0x28($a0)
	sw    $fp, 0x2c($a0)
	sw    $gp, 0x30($a0)
	move  $s0, $a0
	lw    $t0, 0x1c($a0)
	lw    $t1, 0x18($a0)
	beqz  $t0, 2f
	nop
1:	sw    $zero, 0($t1)
	addiu $t0, -4
	bgtz  $t0, 1b
	addiu $t1, 4
2:	lw    $t3, 0x20($s0)
	lw    $t1, 0x24($s0)
	beqz  $t3, 3f
	nop
	addu  $sp, $t3, $t1
	move  $fp, $sp
3:	lw    $gp, 0x04($s0)
	lw    $t2, 0x00($s0)
	move  $a0, $a1
	jalr  $t2
	move  $a1, $a2
	lw    $ra, 0x34($s0)
	lw    $sp, 0x28($s0)
	lw    $fp, 0x2c($s0)
	lw    $gp, 0x30($s0)
	lw    $s0, 0x38($s0)
	jr    $ra
	li    $v0, 1

/* Keep third-party notices in the ROM and therefore in cores that embed it. */
	.section .romdata.notices, "a", @progbits
	.incbin "NOTICE"
	.byte 0

/* Public API wrappers with documented o32 caller-stack side effects. */
 .section .text, "ax", @progbits
 .global biosGpuDw
biosGpuDw:
 sw $a1,4($sp)
 sw $a2,8($sp)
 sw $a3,12($sp)
 lw $t0,16($sp)
 addiu $sp,-32
 sw $ra,24($sp)
 sw $t0,16($sp)
 la $t9,gpuDw
 jalr $t9
 nop
 lw $ra,24($sp)
 addiu $sp,32
 jr $ra
 sw $v0,16($sp)
 .global biosGpuDma
biosGpuDma:
 sw $a1,4($sp)
 sw $a2,8($sp)
 sw $a3,12($sp)
 la $t9,gpuMemToVram
 jr $t9
 nop
 .global biosGp1
biosGp1:
 lui $t0,0xbf80
 jr $ra
 sw $a0,0x1814($t0)
 .global biosInitPadHigh
biosInitPadHigh:
 sw $a2,8($sp)
 sw $a3,12($sp)
 la $t9,initPadHigh
 jr $t9
 nop
