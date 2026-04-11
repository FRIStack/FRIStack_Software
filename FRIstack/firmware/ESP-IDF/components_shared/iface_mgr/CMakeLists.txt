idf_component_register(
    SRCS "src/iface_mgr.c"
    INCLUDE_DIRS "include"
    REQUIRES log console_local
    PRIV_REQUIRES console
)
