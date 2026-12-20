/* FUN_611099cc @ 0x611099cc */

void FUN_611099cc(byte *param_1,undefined1 *param_2,uint *param_3)

{
  int iVar1;
  uint uVar2;
  uint uVar3;
  int iVar4;
  uint *puVar5;
  uint uVar6;
  uint uVar7;
  undefined4 uVar8;
  undefined4 uVar9;
  uint uVar10;
  uint uVar11;
  uint local_44;
  uint local_38;
  uint local_34;
  int local_30;
  
  iVar1 = DAT_61109d34;
  local_38 = *param_3 ^
             (((uint)param_1[1] << 0x10 | (uint)*param_1 << 0x18) ^ (uint)param_1[3] |
             (uint)param_1[2] << 8);
  local_34 = param_3[1] ^
             (((uint)param_1[5] << 0x10 | (uint)param_1[4] << 0x18) ^ (uint)param_1[7] |
             (uint)param_1[6] << 8);
  local_44 = param_3[2] ^
             (((uint)param_1[9] << 0x10 | (uint)param_1[8] << 0x18) ^ (uint)param_1[0xb] |
             (uint)param_1[10] << 8);
  uVar10 = (((uint)param_1[0xd] << 0x10 | (uint)param_1[0xc] << 0x18) ^ (uint)param_1[0xf] |
           (uint)param_1[0xe] << 8) ^ param_3[3];
  iVar4 = (int)param_3[0x3c] >> 1;
  puVar5 = param_3;
  local_30 = iVar4;
  while( true ) {
    uVar11 = *(uint *)(DAT_61109d2c + (local_38 >> 0x18) * 4) ^
             *(uint *)(DAT_61109d30 + (uVar10 & 0xff) * 4) ^ puVar5[4] ^
             *(uint *)(DAT_61109d38 + ((local_34 & 0xffffff) >> 0x10) * 4) ^
             *(uint *)(DAT_61109d3c + ((local_44 & 0xffff) >> 8) * 4);
    uVar2 = puVar5[5] ^
            *(uint *)(DAT_61109d2c + (local_34 >> 0x18) * 4) ^
            *(uint *)(DAT_61109d30 + (local_38 & 0xff) * 4) ^
            *(uint *)(DAT_61109d38 + ((local_44 & 0xffffff) >> 0x10) * 4) ^
            *(uint *)(DAT_61109d3c + ((uVar10 & 0xffff) >> 8) * 4);
    uVar6 = *(uint *)(DAT_61109d2c + (local_44 >> 0x18) * 4) ^
            *(uint *)(DAT_61109d30 + (local_34 & 0xff) * 4) ^ puVar5[6] ^
            *(uint *)(DAT_61109d38 + ((uVar10 & 0xffffff) >> 0x10) * 4) ^
            *(uint *)(DAT_61109d3c + ((local_38 & 0xffff) >> 8) * 4);
    uVar10 = *(uint *)(DAT_61109d2c + (uVar10 >> 0x18) * 4) ^
             *(uint *)(DAT_61109d30 + (local_44 & 0xff) * 4) ^ puVar5[7] ^
             *(uint *)(DAT_61109d38 + ((local_38 & 0xffffff) >> 0x10) * 4) ^
             *(uint *)(DAT_61109d3c + ((local_34 & 0xffff) >> 8) * 4);
    local_30 = local_30 + -1;
    if (local_30 == 0) break;
    local_38 = *(uint *)(DAT_61109d2c + (uVar11 >> 0x18) * 4) ^
               *(uint *)(DAT_61109d30 + (uVar10 & 0xff) * 4) ^ puVar5[8] ^
               *(uint *)(DAT_61109d38 + ((uVar2 & 0xffffff) >> 0x10) * 4) ^
               *(uint *)(DAT_61109d3c + ((uVar6 & 0xffff) >> 8) * 4);
    local_34 = *(uint *)(DAT_61109d2c + (uVar2 >> 0x18) * 4) ^
               *(uint *)(DAT_61109d30 + (uVar11 & 0xff) * 4) ^ puVar5[9] ^
               *(uint *)(DAT_61109d38 + ((uVar6 & 0xffffff) >> 0x10) * 4) ^
               *(uint *)(DAT_61109d3c + ((uVar10 & 0xffff) >> 8) * 4);
    local_44 = *(uint *)(DAT_61109d2c + (uVar6 >> 0x18) * 4) ^
               *(uint *)(DAT_61109d30 + (uVar2 & 0xff) * 4) ^ puVar5[10] ^
               *(uint *)(DAT_61109d38 + ((uVar10 & 0xffffff) >> 0x10) * 4) ^
               *(uint *)(DAT_61109d3c + ((uVar11 & 0xffff) >> 8) * 4);
    uVar10 = *(uint *)(DAT_61109d2c + (uVar10 >> 0x18) * 4) ^
             *(uint *)(DAT_61109d30 + (uVar6 & 0xff) * 4) ^ puVar5[0xb] ^
             *(uint *)(DAT_61109d38 + ((uVar11 & 0xffffff) >> 0x10) * 4) ^
             *(uint *)(DAT_61109d3c + ((uVar2 & 0xffff) >> 8) * 4);
    puVar5 = puVar5 + 8;
  }
  uVar7 = param_3[iVar4 * 8];
  uVar3 = *(uint *)(DAT_61109d34 + (uVar11 >> 0x18) * 4) & 0xff000000 ^
          (uint)*(byte *)(DAT_61109d34 + (uVar10 & 0xff) * 4) ^ uVar7;
  uVar8 = *(undefined4 *)(DAT_61109d34 + ((uVar2 & 0xffffff) >> 0x10) * 4);
  uVar9 = *(undefined4 *)(DAT_61109d34 + ((uVar6 & 0xffff) >> 8) * 4);
  *param_2 = (char)(uVar3 >> 0x18);
  param_2[1] = (byte)(uVar7 >> 0x10) ^ (byte)((uint)uVar8 >> 0x10);
  param_2[3] = (char)uVar3;
  param_2[2] = (byte)(uVar7 >> 8) ^ (byte)((uint)uVar9 >> 8);
  uVar3 = param_3[iVar4 * 8 + 1];
  uVar7 = uVar3 ^ *(uint *)(iVar1 + (uVar2 >> 0x18) * 4) & 0xff000000 ^
                  (uint)*(byte *)(iVar1 + (uVar11 & 0xff) * 4);
  uVar8 = *(undefined4 *)(iVar1 + ((uVar6 & 0xffffff) >> 0x10) * 4);
  uVar9 = *(undefined4 *)(iVar1 + ((uVar10 & 0xffff) >> 8) * 4);
  param_2[4] = (char)(uVar7 >> 0x18);
  param_2[5] = (byte)(uVar3 >> 0x10) ^ (byte)((uint)uVar8 >> 0x10);
  param_2[7] = (char)uVar7;
  param_2[6] = (byte)(uVar3 >> 8) ^ (byte)((uint)uVar9 >> 8);
  uVar3 = param_3[iVar4 * 8 + 2];
  uVar7 = uVar3 ^ *(uint *)(iVar1 + (uVar6 >> 0x18) * 4) & 0xff000000 ^
                  (uint)*(byte *)(iVar1 + (uVar2 & 0xff) * 4);
  uVar8 = *(undefined4 *)(iVar1 + ((uVar10 & 0xffffff) >> 0x10) * 4);
  uVar9 = *(undefined4 *)(iVar1 + ((uVar11 & 0xffff) >> 8) * 4);
  param_2[8] = (char)(uVar7 >> 0x18);
  param_2[9] = (byte)(uVar3 >> 0x10) ^ (byte)((uint)uVar8 >> 0x10);
  param_2[10] = (byte)(uVar3 >> 8) ^ (byte)((uint)uVar9 >> 8);
  uVar3 = *(uint *)(iVar1 + (uVar10 >> 0x18) * 4);
  param_2[0xb] = (char)uVar7;
  uVar10 = param_3[iVar4 * 8 + 3];
  uVar6 = uVar3 & 0xff000000 ^ (uint)*(byte *)(iVar1 + (uVar6 & 0xff) * 4) ^ uVar10;
  uVar8 = *(undefined4 *)(iVar1 + ((uVar11 & 0xffffff) >> 0x10) * 4);
  uVar9 = *(undefined4 *)(iVar1 + ((uVar2 & 0xffff) >> 8) * 4);
  param_2[0xc] = (char)(uVar6 >> 0x18);
  param_2[0xd] = (byte)(uVar10 >> 0x10) ^ (byte)((uint)uVar8 >> 0x10);
  param_2[0xe] = (byte)(uVar10 >> 8) ^ (byte)((uint)uVar9 >> 8);
  param_2[0xf] = (char)uVar6;
  return;
}

