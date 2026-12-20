/* FUN_6110bba8 @ 0x6110bba8 */

undefined4 FUN_6110bba8(int param_1)

{
  char cVar1;
  int iVar2;
  int iVar3;
  undefined4 uVar4;
  int iVar5;
  int iVar6;
  int iVar7;
  
  iVar2 = DAT_6110bc48;
  iVar5 = 0;
  iVar3 = 0x10;
  do {
    if (*(int *)(param_1 + iVar3) != iVar2) {
      FUN_611070e8(0xffffffff,DAT_6110bc44,DAT_6110bc48);
      return 0xffffffff;
    }
    cVar1 = *(char *)(param_1 + iVar3 + 4);
    if (cVar1 == '\0') {
      if (iVar5 < 2) {
        uVar4 = DAT_6110bc5c;
        goto LAB_6110bc2c;
      }
      break;
    }
    iVar7 = param_1 + iVar3 + 0x10;
    iVar6 = *(int *)(param_1 + iVar3 + 0xc);
    iVar3 = iVar3 + 0x10 + (uint)*(ushort *)(iVar7 + 0xc);
    FUN_611070e8(1,DAT_6110bc4c,iVar6);
    iVar7 = FUN_61100524(iVar7,cVar1);
    if (iVar7 != 0) {
      return 0xffffffff;
    }
    iVar7 = FUN_61100074(param_1 + iVar3,iVar6);
    if (iVar7 == -1) {
      FUN_611070e8(0xffffffff,DAT_6110bc50);
      return 0xffffffff;
    }
    iVar5 = iVar5 + 1;
    FUN_611070e8(1,DAT_6110bc54);
    iVar3 = iVar3 + iVar6;
  } while (iVar5 != 0x20);
  uVar4 = DAT_6110bc58;
LAB_6110bc2c:
  FUN_611070e8(1,DAT_6110bc60,iVar5,uVar4);
  return 0;
}

