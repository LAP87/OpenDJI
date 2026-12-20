/* FUN_61101a6c @ 0x61101a6c */

undefined4 FUN_61101a6c(int param_1,undefined4 param_2)

{
  undefined4 *puVar1;
  undefined4 uVar2;
  int iVar3;
  undefined4 local_14;
  
  iVar3 = param_1;
  local_14 = param_2;
  FUN_611019f6(&local_14);
  puVar1 = DAT_61101ab8;
  *DAT_61101ab8 = 1;
  if (*(char *)(param_1 + 4) == '\0') {
    uVar2 = FUN_611020dc(param_1 + 0xc,param_2,0,puVar1,iVar3);
  }
  else if ((*(uint *)(param_1 + 8) & 1) == 0) {
    uVar2 = 0;
  }
  else {
    *(undefined1 *)(param_1 + 4) = 0;
    uVar2 = 0;
  }
  *puVar1 = 0;
  FUN_611019d6(local_14);
  return uVar2;
}

