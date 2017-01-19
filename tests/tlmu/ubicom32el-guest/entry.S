	.equ	_stack,0x19000000
	.global	_start
_start:
	moveai sp,#%hi(_stack+0x1000-8)
	lea.4 sp,%lo(_stack+0x1000-8)(sp)
	moveai a5,#%hi(run)
	lea.4 a5,%lo(run)(a5)
	calli a5,0(a5)		
