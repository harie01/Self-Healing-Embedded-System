from elftools.elf.elffile import ELFFile
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_MODE_MCLASS,UC_HOOK_MEM_INVALID,UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_MSP,UC_ARM_REG_PC,UC_ARM_REG_XPSR,UC_ARM_REG_LR
from capstone import Cs,CS_ARCH_ARM,CS_MODE_THUMB
p=r'D:\Temp\AegisMem-local-validation\firmware-build-verified\aegismem_stm32l432.elf'
with open(p,'rb') as f:
 e=ELFFile(f); image=[(s['p_paddr'],s.data()) for s in e.iter_segments() if s['p_type']=='PT_LOAD' and s['p_filesz']]
 v=next(d for a,d in image if a==0x08000000); msp=int.from_bytes(v[:4],'little'); reset=int.from_bytes(v[4:8],'little'); pc=reset&~1
 sym={x.name:x['st_value'] for sec in e.iter_sections() if sec.name=='.symtab' for x in sec.iter_symbols()}
 print('PT_LOAD',[(hex(a),len(d)) for a,d in image],'MSP',hex(msp),'reset',hex(reset))
u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
u.mem_map(0x08000000,0x100000); u.mem_map(0x20000000,0x10000); u.mem_map(0x40000000,0x20000000); u.mem_map(0xE0000000,0x100000)
for a,d in image: u.mem_write(a,d)
# Unicorn lacks MRS MSP support: equivalent MOV R2,SP + NOP for this instruction only.
u.mem_write(0x08001208,bytes.fromhex('6a4600bf'))
# Minimal SPI1 status shim: TXE=1 and RXNE=1; this is not a peripheral timing model.
u.mem_write(0x40013008,(3).to_bytes(4,'little'))
u.mem_write(0x4001381c,(0xC0).to_bytes(4,'little'))  # USART1 TXE=1, TC=1 status shim
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB); count=0; last=pc; stop='instruction cap'
def hook(uc,a,size,user):
 global count,last
 count+=1; last=a
 if count<=20:
  z=next(md.disasm(bytes(uc.mem_read(a,size)),a),None)
  if z: print(f'{count:04d} {a:08X}: {z.mnemonic} {z.op_str}')
 if count>=300000: uc.emu_stop()
def invalid(uc,access,a,size,value,user):
 global stop
 stop=f'unmapped access {access} at {a:08X}'; return False
u.hook_add(UC_HOOK_CODE,hook); u.hook_add(UC_HOOK_MEM_INVALID,invalid)
u.reg_write(UC_ARM_REG_MSP,msp); u.reg_write(UC_ARM_REG_PC,pc|1); u.reg_write(UC_ARM_REG_XPSR,0x01000000)
try:
 u.emu_start(pc|1,0,count=300000)
 if count<300000: stop='firmware/hook stopped'
except Exception as ex: stop=type(ex).__name__+': '+str(ex)
# Run the compiled watermark sampler against the stack accumulated by firmware emulation.
count=0
u.reg_write(UC_ARM_REG_LR,0x08000001)
u.reg_write(UC_ARM_REG_PC,0x0800127D)
try: u.emu_start(0x0800127D,0x08000000,count=100000)
except Exception as ex: print('watermark sample error',type(ex).__name__,str(ex))
print('instructions',count,'last_pc',hex(last),'stop',stop,'MSP',hex(u.reg_read(UC_ARM_REG_MSP)))
for name in ['aegis_stack_watermark_initialized','aegis_stack_watermark_peak_used_bytes','aegis_stack_watermark_overflow_detected']:
 if name in sym:
  a=sym[name]; print(name,hex(a),int.from_bytes(u.mem_read(a,4),'little'))
print('CAVEAT: synthetic zero-backed MMIO and SPI1/USART1 status shims; not STM32L432 silicon or physical stack proof.')







