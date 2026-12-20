/* FUN_6110c188 @ 0x6110c188 */

undefined8 FUN_6110c188(uint param_1,uint param_2,uint param_3)

{
  return CONCAT44(param_2 >> (param_3 & 0xff),
                  param_1 >> (param_3 & 0xff) | param_2 >> (param_3 - 0x20 & 0xff) |
                  param_2 << (-(param_3 - 0x20) & 0xff));
}

