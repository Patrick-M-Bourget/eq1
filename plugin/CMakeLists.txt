# Keep host identity stable across releases.
plugkit_add_effect(eq1
    PRODUCT_NAME "eq1"
    COMPANY_NAME "eq1"
    BUNDLE_ID "com.pbourget.eq1"
    PLUGIN_MANUFACTURER_CODE Pmbg
    PLUGIN_CODE Eq01
    UI_MODULE eq
    DIRECT_DSP
    VST3_CATEGORIES EQ
    AAX_CATEGORY AAX_ePlugInCategory_EQ
    CLAP_FEATURES equalizer
    LTO "${EQ1_LTO}"
    STRIP "${EQ1_STRIP}")
