/* FUN_61103194 @ 0x61103194 */

void FUN_61103194(undefined4 param_1,uint param_2,int param_3,undefined4 param_4)

{
  uint uVar1;
  uint uVar2;
  
  uVar1 = DAT_611031ec & param_2;
  if ((int)uVar1 < 0) {
    uVar1 = (uVar1 - 1 | 0xffffffe0) + 1;
  }
  uVar2 = (int)param_2 / 0x20 & 0xff;
  FUN_6110306c(uVar2,uVar1 & 0xff,1,param_4,param_1,param_2,param_3);
  FUN_6110307e(uVar2,uVar1 & 0xff,param_3 != 0);
  FUN_611070e8(1,DAT_611031f0,param_2,param_3,(int)param_2 / 0x20,uVar1);
  return;
}

