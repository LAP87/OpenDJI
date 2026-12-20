/* FUN_6110364a @ 0x6110364a */

undefined4 FUN_6110364a(undefined4 param_1,undefined4 param_2)

{
  int iVar1;
  int iVar2;
  
  iVar2 = 0xfffffff;
  do {
    iVar1 = FUN_61103630(param_1,5);
    if (iVar1 << 0x19 < 0) {
      FUN_61103618(param_1,0,param_2);
      return 0;
    }
    iVar2 = iVar2 + -1;
  } while (iVar2 != 0);
  return 0xffffffff;
}

