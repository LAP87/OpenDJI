/* FUN_611022a4 @ 0x611022a4 */

undefined4 FUN_611022a4(int param_1,undefined4 param_2)

{
  undefined4 *puVar1;
  undefined4 uVar2;
  int iVar3;
  undefined4 local_14;
  
  puVar1 = DAT_611022fc;
  iVar3 = param_1;
  local_14 = param_2;
  FUN_61101d18(&local_14);
  *puVar1 = 1;
  FUN_61102234(param_1 + 0x48,0,0xffffffde,1,iVar3);
  if (*(int *)(param_1 + 0x18) == 5) {
    *(uint *)(param_1 + 0x20) = *(uint *)(param_1 + 0x20) & 0xfffffffe;
    *puVar1 = 0;
    FUN_61101d10(local_14);
    uVar2 = FUN_61102144(param_1,0,0);
  }
  else {
    *(uint *)(param_1 + 0x20) = *(uint *)(param_1 + 0x20) | 1;
    *puVar1 = 0;
    FUN_61101d10(local_14);
    uVar2 = 0;
  }
  return uVar2;
}

