#ifndef IOS6_LEO_ABOUT_MODEL_H
#define IOS6_LEO_ABOUT_MODEL_H

/* AboutController reads model-number as CFData on IOPlatformExpertDevice.
 * Publish truthful board metadata; gIODTModelKey/ProductType stay independent.
 * The byte-data overload includes the NUL expected by stringWithCString:.
 * IORegistryEntry is declared by the including platform source (or test sink).
 */
static inline bool ios6leo_publish_about_model(IORegistryEntry *provider)
{
    static const char regionInfo[] = "";
    static const char modelNumber[] = "HTC HD2";
    /* About appends this inherited Apple sales suffix to the model string.
     * Clear it first; no HTC sales-region value is established.
     */
    if (!provider || !provider->setProperty("region-info",
                                            (void *)regionInfo,
                                            sizeof(regionInfo)))
        return false;
    return provider->setProperty("model-number",
                                             (void *)modelNumber,
                                             sizeof(modelNumber));
}

#endif
