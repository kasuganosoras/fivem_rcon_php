PHP_ARG_ENABLE(fivem_rcon, whether to enable FiveM Rcon support,
[  --enable-fivem_rcon           Enable FiveM Rcon support], yes)

if test "$PHP_FIVEM_RCON" != "no"; then
  AC_DEFINE(HAVE_FIVEM_RCON, 1, [Whether you have FiveM Rcon])
  PHP_NEW_EXTENSION(fivem_rcon, fivem_rcon.c, $ext_shared)
fi