/* FUN_611026e4 @ 0x611026e4 */

uint FUN_611026e4(int param_1,int param_2)

{
  uint uVar1;
  int iVar2;
  
  uVar1 = 0xffff;
  for (iVar2 = 0; iVar2 != param_2; iVar2 = iVar2 + 1) {
    uVar1 = ((uVar1 & 0xff) << 8 | uVar1 >> 8) ^ (uint)*(byte *)(param_1 + iVar2);
    uVar1 = uVar1 ^ (uVar1 & 0xff) >> 4;
    uVar1 = uVar1 ^ uVar1 << 0xc;
    uVar1 = uVar1 & 0xffff ^ (uVar1 & 0xff) << 5;
  }
  return uVar1;
}

