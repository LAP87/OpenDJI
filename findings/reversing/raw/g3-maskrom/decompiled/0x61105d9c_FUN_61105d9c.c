/* FUN_61105d9c @ 0x61105d9c */

void FUN_61105d9c(int *param_1)

{
  int iVar1;
  
  iVar1 = *param_1;
  *(uint *)(iVar1 + 0xc110) = *(uint *)(iVar1 + 0xc110) & 0xfffffeff;
  *(uint *)(iVar1 + 0xc110) = *(uint *)(iVar1 + 0xc110) & 0xfffff7ff;
  *(uint *)(iVar1 + 0xc110) = *(uint *)(iVar1 + 0xc110) & 0xffffcfff | 0x2000;
  *(uint *)(iVar1 + 0xc110) = *(uint *)(iVar1 + 0xc110) & 0xffff3fff;
  *(uint *)(iVar1 + 0xc110) = *(uint *)(iVar1 + 0xc110) | 0x10000;
  *(uint *)(iVar1 + 0xc110) = *(uint *)(iVar1 + 0xc110) & 0x7ffff | 0x100000;
  *(uint *)(iVar1 + 0xc110) = *(uint *)(iVar1 + 0xc110) & 0xfffffbff;
  *(uint *)(iVar1 + 0xc700) = *(uint *)(iVar1 + 0xc700) & 0xfffffff8;
  return;
}

