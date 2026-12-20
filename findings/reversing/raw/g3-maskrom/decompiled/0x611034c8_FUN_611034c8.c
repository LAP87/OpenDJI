/* FUN_611034c8 @ 0x611034c8 */

int FUN_611034c8(undefined4 *param_1,int param_2,uint param_3,undefined4 param_4,int param_5)

{
  int iVar1;
  uint uVar2;
  uint uVar3;
  uint uVar4;
  undefined1 local_12c;
  undefined1 local_12b;
  undefined1 local_12a;
  undefined1 local_129;
  undefined1 local_128 [260];
  
  while( true ) {
    if (param_3 == 0) {
      return 0;
    }
    local_12b = (undefined1)((uint)param_5 >> 0x10);
    local_12a = (undefined1)((uint)param_5 >> 8);
    uVar4 = param_3;
    if (0xff < param_3) {
      uVar4 = 0x100;
    }
    local_12c = 2;
    local_129 = (undefined1)param_5;
    uVar2 = 0;
    do {
      uVar3 = uVar2 + 1;
      local_128[uVar2] = *(undefined1 *)(param_2 + uVar2);
      uVar2 = uVar3;
    } while (uVar3 < uVar4);
    iVar1 = FUN_61103270(param_1);
    if (iVar1 != 0) break;
    iVar1 = FUN_61103240(*param_1,&local_12c,uVar4 + 4,0,0,1);
    if (iVar1 != 0) {
      FUN_611070e8(0xffffffff,DAT_611035c0,DAT_611035c4);
      goto LAB_611035a8;
    }
    uVar2 = (uint)(param_1[4] * 1000) / 10;
    while( true ) {
      if (uVar2 == 0) goto LAB_61103580;
      iVar1 = FUN_61103252(param_1);
      if (iVar1 == 0) break;
      FUN_611025bc(10);
      uVar2 = uVar2 - 1;
    }
    if ((int)(uVar2 - 1) < 1) {
LAB_61103580:
      FUN_611070e8(0xffffffff,DAT_611035c8);
      iVar1 = -1;
      goto LAB_611035a8;
    }
    param_5 = param_5 + uVar4;
    param_3 = param_3 - uVar4;
    param_2 = param_2 + uVar4;
  }
  FUN_611070e8(0xffffffff,DAT_611035bc);
LAB_611035a8:
  FUN_611070e8(0xffffffff,DAT_611035cc,iVar1);
  return iVar1;
}

