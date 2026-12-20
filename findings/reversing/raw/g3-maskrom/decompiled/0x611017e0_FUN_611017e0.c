/* FUN_611017e0 @ 0x611017e0 */

uint FUN_611017e0(void)

{
  int iVar1;
  
  iVar1 = FUN_6110018c();
  if (iVar1 == 0) {
    return 8;
  }
  return (*DAT_611017f8 & 0xffff) >> 0xc;
}

