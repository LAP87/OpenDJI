/* FUN_61108c80 @ 0x61108c80 */

undefined1 * FUN_61108c80(int param_1,undefined4 param_2,uint param_3,uint param_4,uint param_5)

{
  undefined1 *puVar1;
  undefined1 *puVar2;
  uint uVar3;
  int iVar4;
  
  iVar4 = DAT_61108cb8;
  if ((param_5 & 0x100) != 0) {
    iVar4 = DAT_61108cbc;
  }
  *(undefined1 *)(param_1 + 0x1f) = 0;
  puVar1 = (undefined1 *)(param_1 + 0x1e);
  do {
    puVar2 = puVar1;
    uVar3 = param_3 & 0xf;
    param_3 = param_3 >> 4 | param_4 << 0x1c;
    param_4 = param_4 >> 4;
    *puVar2 = *(undefined1 *)(iVar4 + uVar3);
    puVar1 = puVar2 + -1;
  } while (param_3 != 0 || param_4 != 0);
  return puVar2;
}

