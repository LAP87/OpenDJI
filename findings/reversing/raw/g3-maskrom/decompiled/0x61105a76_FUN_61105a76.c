/* FUN_61105a76 @ 0x61105a76 */

void FUN_61105a76(undefined4 *param_1,int param_2,int param_3)

{
  undefined4 local_2c [2];
  undefined4 local_24;
  uint local_20;
  uint local_1c;
  
  local_2c[0] = 1;
  local_24 = 0;
  local_20 = (uint)*(byte *)(param_1 + param_2 * 0x90 + 2) << 0x1a | 0x500 |
             param_1[param_2 * 0x90 + 3] << 0x19;
  local_1c = param_1[param_2 * 0x90 + 6] << 0x16 | param_1[param_2 * 0x90 + 4] << 1 |
             (uint)*(byte *)((int)param_1 + param_2 * 0x240 + 0x1d) << 0x11 |
             (uint)*(ushort *)(param_1 + param_2 * 0x90 + 5) << 3 | param_3 << 0x1e;
  FUN_61105938(*param_1,*(undefined1 *)(param_1 + param_2 * 0x90 + 7),local_2c);
  return;
}

