/* FUN_611025f4 @ 0x611025f4 */

uint FUN_611025f4(uint param_1,byte *param_2,uint param_3)

{
  byte *pbVar1;
  byte *pbVar2;
  uint uVar3;
  
  if (param_2 == (byte *)0x0) {
    return 0;
  }
  param_1 = ~param_1;
  for (pbVar2 = param_2; (byte *)0x7 < param_2 + (param_3 - (int)pbVar2); pbVar2 = pbVar2 + 8) {
    uVar3 = *(uint *)(DAT_611026b8 + ((*pbVar2 ^ param_1) & 0xff) * 4) ^ param_1 >> 8;
    uVar3 = *(uint *)(DAT_611026b8 + ((pbVar2[1] ^ uVar3) & 0xff) * 4) ^ uVar3 >> 8;
    uVar3 = *(uint *)(DAT_611026b8 + ((pbVar2[2] ^ uVar3) & 0xff) * 4) ^ uVar3 >> 8;
    uVar3 = *(uint *)(DAT_611026b8 + ((pbVar2[3] ^ uVar3) & 0xff) * 4) ^ uVar3 >> 8;
    uVar3 = *(uint *)(DAT_611026b8 + ((pbVar2[4] ^ uVar3) & 0xff) * 4) ^ uVar3 >> 8;
    uVar3 = *(uint *)(DAT_611026b8 + ((pbVar2[5] ^ uVar3) & 0xff) * 4) ^ uVar3 >> 8;
    uVar3 = *(uint *)(DAT_611026b8 + ((pbVar2[6] ^ uVar3) & 0xff) * 4) ^ uVar3 >> 8;
    param_1 = *(uint *)(DAT_611026b8 + ((pbVar2[7] ^ uVar3) & 0xff) * 4) ^ uVar3 >> 8;
  }
  if ((param_3 & 7) != 0) {
    pbVar2 = param_2 + (param_3 & 0xfffffff8);
    do {
      pbVar1 = pbVar2 + 1;
      param_1 = *(uint *)(DAT_611026b8 + ((*pbVar2 ^ param_1) & 0xff) * 4) ^ param_1 >> 8;
      pbVar2 = pbVar1;
    } while (pbVar1 != param_2 + (param_3 & 0xfffffff8) + (param_3 & 7));
  }
  return ~param_1;
}

