/* FUN_6110a392 @ 0x6110a392 */

int FUN_6110a392(int param_1,undefined4 param_2,int param_3)

{
  uint uVar1;
  int iVar2;
  undefined1 auStack_120 [64];
  undefined1 auStack_e0 [64];
  undefined1 auStack_a0 [8];
  undefined1 auStack_98 [132];
  
  FUN_61108834(auStack_a0,0,0x88);
  FUN_611087a6(auStack_120,param_2,param_3);
  iVar2 = param_1 + (0x17f - param_3);
  FUN_6110a322(param_1,0x17f - param_3,iVar2,param_3);
  FUN_611087a6(auStack_98,auStack_120,param_3);
  FUN_611087a6(auStack_98 + param_3,param_1 + param_3 * -2 + 0x17f,param_3);
  FUN_6110aad8(auStack_a0,param_3 * 2 + 8,auStack_e0);
  uVar1 = FUN_61109468(iVar2,auStack_e0,param_3);
  iVar2 = 1 - uVar1;
  if (1 < uVar1) {
    iVar2 = 0;
  }
  return iVar2;
}

