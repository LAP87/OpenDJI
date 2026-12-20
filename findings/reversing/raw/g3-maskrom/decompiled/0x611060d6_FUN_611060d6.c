/* FUN_611060d6 @ 0x611060d6 */

void FUN_611060d6(byte param_1,ushort param_2,int param_3,undefined4 param_4)

{
  undefined4 *puVar1;
  
  puVar1 = (undefined4 *)FUN_611086ec(param_3 + 0xc);
  if (puVar1 != (undefined4 *)0x0) {
    *puVar1 = 0;
    *(ushort *)(puVar1 + 1) = param_2 | (ushort)param_1 << 8;
    *(short *)((int)puVar1 + 6) = (short)param_3;
    puVar1[2] = param_4;
    *(char *)(puVar1 + 3) = (char)param_3;
    *(byte *)((int)puVar1 + 0xd) = param_1;
  }
  return;
}

