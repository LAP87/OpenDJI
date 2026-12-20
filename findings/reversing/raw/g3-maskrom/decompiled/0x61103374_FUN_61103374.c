/* FUN_61103374 @ 0x61103374 */

undefined4 FUN_61103374(undefined4 param_1,int param_2,uint param_3,int param_4)

{
  undefined4 uVar1;
  int iVar2;
  uint uVar3;
  int iVar4;
  int iVar5;
  bool bVar6;
  
  uVar3 = param_2 + 0xfff;
  uVar1 = 1;
  iVar4 = param_4;
  for (iVar5 = 0; iVar5 < (int)(uVar3 >> 0x10); iVar5 = iVar5 + 1) {
    iVar2 = FUN_611032dc(param_1,param_3,0xd8);
    if (iVar2 != 0) {
      uVar1 = DAT_6110341c;
      goto LAB_611033dc;
    }
    bVar6 = 0xfffeffff < param_3;
    param_3 = param_3 + 0x10000;
    param_4 = param_4 + (uint)bVar6;
    uVar1 = 0;
  }
  iVar5 = 0;
  do {
    if (-((int)(uVar3 * 0x10000) >> 0x1f) <= iVar5) {
      iVar4 = 0;
      while( true ) {
        if ((int)((uVar3 & 0x7fff) >> 0xc) <= iVar4) {
          return uVar1;
        }
        iVar5 = FUN_611032dc(param_1,param_3,0x20);
        if (iVar5 != 0) break;
        bVar6 = 0xffffefff < param_3;
        param_3 = param_3 + 0x1000;
        param_4 = param_4 + (uint)bVar6;
        iVar4 = iVar4 + 1;
        uVar1 = 0;
      }
      uVar1 = DAT_61103424;
LAB_611033dc:
      FUN_611070e8(0xffffffff,uVar1,param_3,param_4);
      return 0xffffffff;
    }
    iVar5 = FUN_611032dc(param_1,param_3,0x52,iVar5,iVar4);
    if (iVar5 != 0) {
      uVar1 = DAT_61103420;
      goto LAB_611033dc;
    }
    bVar6 = 0xffff7fff < param_3;
    param_3 = param_3 + 0x8000;
    param_4 = param_4 + (uint)bVar6;
    iVar5 = 1;
    uVar1 = 0;
  } while( true );
}

