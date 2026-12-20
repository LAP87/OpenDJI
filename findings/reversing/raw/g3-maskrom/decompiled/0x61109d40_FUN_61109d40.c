/* FUN_61109d40 @ 0x61109d40 */

void FUN_61109d40(byte *param_1,undefined1 *param_2,uint *param_3)

{
  byte bVar1;
  int iVar2;
  uint uVar3;
  uint uVar4;
  int iVar5;
  uint *puVar6;
  uint uVar7;
  uint uVar8;
  uint uVar9;
  undefined4 uVar10;
  undefined4 uVar11;
  uint uVar12;
  uint uVar13;
  uint local_40;
  uint local_38;
  uint local_34;
  int local_30;
  
  iVar2 = DAT_6110a090;
  local_38 = *param_3 ^
             (((uint)param_1[1] << 0x10 | (uint)*param_1 << 0x18) ^ (uint)param_1[3] |
             (uint)param_1[2] << 8);
  local_34 = param_3[1] ^
             (((uint)param_1[5] << 0x10 | (uint)param_1[4] << 0x18) ^ (uint)param_1[7] |
             (uint)param_1[6] << 8);
  local_40 = param_3[2] ^
             (((uint)param_1[9] << 0x10 | (uint)param_1[8] << 0x18) ^ (uint)param_1[0xb] |
             (uint)param_1[10] << 8);
  uVar7 = (((uint)param_1[0xd] << 0x10 | (uint)param_1[0xc] << 0x18) ^ (uint)param_1[0xf] |
          (uint)param_1[0xe] << 8) ^ param_3[3];
  iVar5 = (int)param_3[0x3c] >> 1;
  puVar6 = param_3;
  local_30 = iVar5;
  while( true ) {
    uVar12 = *(uint *)(DAT_6110a088 + (local_38 >> 0x18) * 4) ^
             *(uint *)(DAT_6110a08c + (local_34 & 0xff) * 4) ^ puVar6[4] ^
             *(uint *)(DAT_6110a094 + ((uVar7 & 0xffffff) >> 0x10) * 4) ^
             *(uint *)(DAT_6110a098 + ((local_40 & 0xffff) >> 8) * 4);
    uVar13 = *(uint *)(DAT_6110a088 + (local_34 >> 0x18) * 4) ^
             *(uint *)(DAT_6110a08c + (local_40 & 0xff) * 4) ^ puVar6[5] ^
             *(uint *)(DAT_6110a094 + ((local_38 & 0xffffff) >> 0x10) * 4) ^
             *(uint *)(DAT_6110a098 + ((uVar7 & 0xffff) >> 8) * 4);
    uVar3 = *(uint *)(DAT_6110a098 + ((local_38 & 0xffff) >> 8) * 4) ^
            *(uint *)(DAT_6110a088 + (local_40 >> 0x18) * 4) ^
            *(uint *)(DAT_6110a08c + (uVar7 & 0xff) * 4) ^ puVar6[6] ^
            *(uint *)(DAT_6110a094 + ((local_34 & 0xffffff) >> 0x10) * 4);
    uVar7 = *(uint *)(DAT_6110a088 + (uVar7 >> 0x18) * 4) ^
            *(uint *)(DAT_6110a08c + (local_38 & 0xff) * 4) ^ puVar6[7] ^
            *(uint *)(DAT_6110a094 + ((local_40 & 0xffffff) >> 0x10) * 4) ^
            *(uint *)(DAT_6110a098 + ((local_34 & 0xffff) >> 8) * 4);
    local_30 = local_30 + -1;
    if (local_30 == 0) break;
    local_38 = *(uint *)(DAT_6110a088 + (uVar12 >> 0x18) * 4) ^
               *(uint *)(DAT_6110a08c + (uVar13 & 0xff) * 4) ^ puVar6[8] ^
               *(uint *)(DAT_6110a094 + ((uVar7 & 0xffffff) >> 0x10) * 4) ^
               *(uint *)(DAT_6110a098 + ((uVar3 & 0xffff) >> 8) * 4);
    local_34 = *(uint *)(DAT_6110a088 + (uVar13 >> 0x18) * 4) ^
               *(uint *)(DAT_6110a08c + (uVar3 & 0xff) * 4) ^ puVar6[9] ^
               *(uint *)(DAT_6110a094 + ((uVar12 & 0xffffff) >> 0x10) * 4) ^
               *(uint *)(DAT_6110a098 + ((uVar7 & 0xffff) >> 8) * 4);
    local_40 = *(uint *)(DAT_6110a088 + (uVar3 >> 0x18) * 4) ^
               *(uint *)(DAT_6110a08c + (uVar7 & 0xff) * 4) ^ puVar6[10] ^
               *(uint *)(DAT_6110a094 + ((uVar13 & 0xffffff) >> 0x10) * 4) ^
               *(uint *)(DAT_6110a098 + ((uVar12 & 0xffff) >> 8) * 4);
    uVar7 = *(uint *)(DAT_6110a088 + (uVar7 >> 0x18) * 4) ^
            *(uint *)(DAT_6110a08c + (uVar12 & 0xff) * 4) ^ puVar6[0xb] ^
            *(uint *)(DAT_6110a094 + ((uVar3 & 0xffffff) >> 0x10) * 4) ^
            *(uint *)(DAT_6110a098 + ((uVar13 & 0xffff) >> 8) * 4);
    puVar6 = puVar6 + 8;
  }
  uVar9 = param_3[iVar5 * 8];
  uVar4 = *(uint *)(DAT_6110a090 + (uVar12 >> 0x18) * 4) & 0xff000000 ^
          (uint)*(byte *)(DAT_6110a090 + (uVar13 & 0xff) * 4) ^ uVar9;
  uVar10 = *(undefined4 *)(DAT_6110a090 + ((uVar7 & 0xffffff) >> 0x10) * 4);
  uVar11 = *(undefined4 *)(DAT_6110a090 + ((uVar3 & 0xffff) >> 8) * 4);
  *param_2 = (char)(uVar4 >> 0x18);
  param_2[1] = (byte)(uVar9 >> 0x10) ^ (byte)((uint)uVar10 >> 0x10);
  param_2[3] = (char)uVar4;
  param_2[2] = (byte)(uVar9 >> 8) ^ (byte)((uint)uVar11 >> 8);
  uVar4 = param_3[iVar5 * 8 + 1];
  uVar9 = uVar4 ^ *(uint *)(iVar2 + (uVar13 >> 0x18) * 4) & 0xff000000 ^
                  (uint)*(byte *)(iVar2 + (uVar3 & 0xff) * 4);
  uVar10 = *(undefined4 *)(iVar2 + ((uVar12 & 0xffffff) >> 0x10) * 4);
  uVar11 = *(undefined4 *)(iVar2 + ((uVar7 & 0xffff) >> 8) * 4);
  param_2[4] = (char)(uVar9 >> 0x18);
  param_2[5] = (byte)(uVar4 >> 0x10) ^ (byte)((uint)uVar10 >> 0x10);
  param_2[7] = (char)uVar9;
  param_2[6] = (byte)(uVar4 >> 8) ^ (byte)((uint)uVar11 >> 8);
  uVar4 = param_3[iVar5 * 8 + 2];
  uVar9 = uVar4 ^ *(uint *)(iVar2 + (uVar3 >> 0x18) * 4) & 0xff000000 ^
                  (uint)*(byte *)(iVar2 + (uVar7 & 0xff) * 4);
  uVar10 = *(undefined4 *)(iVar2 + ((uVar13 & 0xffffff) >> 0x10) * 4);
  uVar8 = *(uint *)(iVar2 + (uVar7 >> 0x18) * 4);
  uVar11 = *(undefined4 *)(iVar2 + ((uVar12 & 0xffff) >> 8) * 4);
  param_2[8] = (char)(uVar9 >> 0x18);
  param_2[9] = (byte)(uVar4 >> 0x10) ^ (byte)((uint)uVar10 >> 0x10);
  param_2[0xb] = (char)uVar9;
  bVar1 = *(byte *)(iVar2 + (uVar12 & 0xff) * 4);
  param_2[10] = (byte)(uVar4 >> 8) ^ (byte)((uint)uVar11 >> 8);
  uVar7 = param_3[iVar5 * 8 + 3];
  uVar12 = uVar8 & 0xff000000 ^ (uint)bVar1 ^ uVar7;
  uVar10 = *(undefined4 *)(iVar2 + ((uVar3 & 0xffffff) >> 0x10) * 4);
  uVar11 = *(undefined4 *)(iVar2 + ((uVar13 & 0xffff) >> 8) * 4);
  param_2[0xc] = (char)(uVar12 >> 0x18);
  param_2[0xd] = (byte)(uVar7 >> 0x10) ^ (byte)((uint)uVar10 >> 0x10);
  param_2[0xe] = (byte)(uVar7 >> 8) ^ (byte)((uint)uVar11 >> 8);
  param_2[0xf] = (char)uVar12;
  return;
}

