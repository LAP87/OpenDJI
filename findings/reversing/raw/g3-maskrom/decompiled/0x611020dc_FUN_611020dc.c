/* FUN_611020dc @ 0x611020dc */

undefined4 FUN_611020dc(int param_1,int param_2)

{
  undefined4 uVar1;
  int iVar2;
  int iVar3;
  undefined1 auStack_2c [32];
  
  iVar3 = *DAT_6110213c;
  if (param_2 == 0) {
    uVar1 = 0xfffffff3;
  }
  else {
    *(undefined4 *)(iVar3 + 0xc) = *(undefined4 *)(param_1 + 4);
    *(undefined4 **)(iVar3 + 0x10) = (undefined4 *)(param_1 + 4);
    iVar2 = *(int *)(param_1 + 0xc);
    *(int *)(*(int *)(param_1 + 4) + 4) = iVar3 + 0xc;
    *(int *)(param_1 + 0xc) = iVar2 + 1;
    *(int *)(param_1 + 4) = iVar3 + 0xc;
    *(undefined4 *)(iVar3 + 0x18) = 3;
    *(int *)(iVar3 + 0x24) = param_1;
    *(undefined4 *)(iVar3 + 0x28) = 0;
    if (param_2 != -1) {
      FUN_6110251c(auStack_2c);
      FUN_61102534(auStack_2c,param_2,DAT_61102140,iVar3);
    }
    FUN_61101c7c();
    if (param_2 != -1) {
      FUN_6110254c(auStack_2c);
    }
    uVar1 = *(undefined4 *)(iVar3 + 0x28);
  }
  return uVar1;
}

