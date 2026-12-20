/* FUN_611038bc @ 0x611038bc */

undefined4 FUN_611038bc(undefined4 param_1,undefined4 param_2,int param_3,undefined4 param_4)

{
  int iVar1;
  int iVar2;
  undefined1 *puVar3;
  undefined4 uVar4;
  undefined1 auStack_420 [1028];
  
  if (param_3 == 0) {
    iVar2 = 0;
  }
  else {
    iVar1 = FUN_61109622(param_3);
    iVar2 = FUN_611086ec(iVar1 + 1);
    if (iVar2 == 0) {
      return 0xffffffff;
    }
    FUN_611087a6(iVar2,param_3,iVar1 + 1);
    puVar3 = (undefined1 *)FUN_6110968c(iVar2,0x5f);
    if ((puVar3 != (undefined1 *)0x0) && ((byte)(puVar3[1] - 0x30) < 10)) {
      *puVar3 = 0;
    }
    FUN_611070e8(1,DAT_611039e8,iVar2);
  }
  iVar1 = *DAT_611039ec;
  if (iVar1 == 0) {
    uVar4 = 0x214;
LAB_611039c2:
    uVar4 = FUN_6110b078(param_1,param_2,0,iVar2,uVar4,param_4,0,0);
    thunk_FUN_6110c008(iVar2);
    return uVar4;
  }
  if (iVar1 == 1) {
    iVar1 = (*(code *)*DAT_611039f0)(auStack_420,0x400);
    if (iVar1 == 0) {
      iVar1 = FUN_6110ad68(auStack_420,800,DAT_611039f4);
      if (iVar1 == 0) {
        FUN_6110b56c(auStack_420,800);
        FUN_6110b454(0);
        uVar4 = 0x713;
        goto LAB_611039c2;
      }
      goto LAB_6110394e;
    }
LAB_61103986:
    uVar4 = DAT_611039fc;
  }
  else {
    if (iVar1 != 2) goto LAB_611039d4;
    iVar1 = (*(code *)*DAT_611039f0)(auStack_420,0x400);
    if (iVar1 != 0) goto LAB_61103986;
    iVar1 = FUN_6110ad68(auStack_420,800,DAT_611039f4);
    if (iVar1 == 0) {
      FUN_6110b584(auStack_420,800);
      FUN_6110b454(1);
      uVar4 = 0x613;
      goto LAB_611039c2;
    }
LAB_6110394e:
    uVar4 = DAT_611039f8;
  }
  FUN_611070e8(0xffffffff,uVar4,iVar1);
LAB_611039d4:
  thunk_FUN_6110c008(iVar2);
  return 0xffffffff;
}

