/* FUN_61105bde @ 0x61105bde */

void FUN_61105bde(int *param_1)

{
  ushort uVar1;
  int iVar2;
  
  iVar2 = *param_1;
  uVar1 = *(ushort *)(param_1 + 0x483);
  *(int *)(iVar2 + 0xc400) = param_1[0x482];
  *(undefined4 *)(iVar2 + 0xc404) = 0;
  *(uint *)(iVar2 + 0xc408) = (uint)uVar1;
  *(undefined4 *)(iVar2 + 0xc40c) = 0;
  return;
}

