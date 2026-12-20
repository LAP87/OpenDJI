/* FUN_61103454 @ 0x61103454 */

undefined4 FUN_61103454(undefined4 *param_1,int param_2,int param_3,undefined4 param_4,uint param_5)

{
  int iVar1;
  uint uVar2;
  int iVar3;
  undefined1 local_24;
  undefined1 local_23 [3];
  
  iVar3 = param_3;
  while( true ) {
    uVar2 = param_5;
    if (0xffff < param_5) {
      uVar2 = 0x10000;
    }
    _local_24 = CONCAT31((uint3)CONCAT11((char)((uint)param_3 >> 8),(char)((uint)param_3 >> 0x10)),3
                        );
    _local_24 = CONCAT13((char)param_3,_local_24);
    iVar1 = FUN_61103240(*param_1,&local_24,4,param_2,uVar2,3,iVar3);
    if (iVar1 != 0) break;
    param_3 = param_3 + uVar2;
    param_5 = param_5 - uVar2;
    param_2 = param_2 + uVar2;
    if (param_5 == 0) {
      return 0;
    }
  }
  return 0;
}

