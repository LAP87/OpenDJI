/* FUN_61107d20 @ 0x61107d20 */

void FUN_61107d20(undefined4 param_1)

{
  undefined4 *puVar1;
  int iVar2;
  int iVar3;
  undefined4 uVar4;
  undefined8 uVar5;
  longlong lVar6;
  
  iVar2 = FUN_6110970c(param_1,DAT_61107e40);
  if (iVar2 == 0) {
    return;
  }
  iVar3 = FUN_6110958c(iVar2,DAT_61107e44);
  if (iVar3 == 0) {
    FUN_611043bc(1);
    iVar2 = FUN_61107d08(0,0,0x400000,0);
    if (iVar2 != 0) {
      uVar4 = DAT_61107e48;
LAB_61107d80:
      FUN_6110759c(uVar4);
      FUN_611043bc(0);
      return;
    }
    uVar4 = DAT_61107e4c;
  }
  else {
    iVar3 = FUN_6110958c(iVar2,DAT_61107e50);
    if (iVar3 != 0) {
      iVar3 = FUN_6110958c(iVar2,DAT_61107e5c);
      if (iVar3 == 0) {
        FUN_611043bc();
        uVar5 = FUN_611043c0();
        iVar2 = FUN_61107d08(0,0,(int)uVar5,(int)((ulonglong)uVar5 >> 0x20));
        if (iVar2 != 0) {
          uVar4 = DAT_61107e60;
          goto LAB_61107e34;
        }
        FUN_611070e8(0,DAT_61107e64);
      }
      else {
        iVar3 = FUN_6110958c(iVar2,DAT_61107e68);
        if (iVar3 != 0) {
          iVar3 = FUN_6110bae4(iVar2);
          lVar6 = FUN_6110bb50();
          if ((iVar3 == -1) && (lVar6 == 0)) {
            uVar4 = DAT_61107e6c;
          }
          else {
            iVar2 = FUN_6110958c(iVar2,DAT_61107e70);
            puVar1 = DAT_61107e74;
            if (iVar2 == 0) {
              iVar2 = FUN_61104194(DAT_61107e78,DAT_61107e74,DAT_61107e70);
              if ((iVar2 == 0) && (iVar2 = FUN_61104280(DAT_61107e78,*puVar1), iVar2 == 0))
              goto LAB_61107e12;
            }
            uVar5 = FUN_6110bb34(iVar3);
            iVar2 = FUN_61107d08((int)lVar6,(int)((ulonglong)lVar6 >> 0x20),(int)uVar5,
                                 (int)((ulonglong)uVar5 >> 0x20));
            if (iVar2 == 0) goto LAB_61107e12;
            uVar4 = DAT_61107e80;
          }
LAB_61107e34:
          FUN_6110759c(uVar4);
          return;
        }
      }
      goto LAB_61107e12;
    }
    FUN_611043bc(2);
    iVar2 = FUN_61107d08(0,0,0x400000,0);
    if (iVar2 != 0) {
      uVar4 = DAT_61107e54;
      goto LAB_61107d80;
    }
    uVar4 = DAT_61107e58;
  }
  FUN_611070e8(0,uVar4);
  FUN_611043bc(0);
LAB_61107e12:
  FUN_611075a8(DAT_61107e7c);
  return;
}

