/* FUN_61103270 @ 0x61103270 */

int FUN_61103270(undefined4 *param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  uint uVar2;
  int iVar3;
  bool bVar4;
  undefined1 local_12;
  byte local_11;
  
  local_11 = (byte)((uint)param_4 >> 0x18);
  iVar1 = FUN_61103240(*param_1,&local_12,1,0,0,1,param_3);
  if (-1 < iVar1) {
    iVar3 = 100;
    while (bVar4 = iVar3 != 0, iVar3 = iVar3 + -1, bVar4) {
      uVar2 = (*(code *)param_1[10])(param_1,5,&local_11);
      if (uVar2 == 0) {
        uVar2 = (uint)(local_11 & 2);
      }
      if (0 < (int)uVar2) {
        if (iVar3 != 0) {
          return iVar1;
        }
        break;
      }
      FUN_611025de(1);
    }
    FUN_611070e8(0xffffffff,DAT_611032d4,DAT_611032d8);
    iVar1 = -1;
  }
  return iVar1;
}

