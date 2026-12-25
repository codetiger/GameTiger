#include "engine/assets.h"

#include "generated/alphanumfont.h"
#include "generated/largeSprite.h"
#include "generated/logoSprite.h"
#include "generated/menuSprite.h"

Image alphanumfont(Size2(alphanumfont_img_width, alphanumfont_img_height), alphanumfontPaletteColors, alphanumfontPaletteAlphas, alphanumfont_pixel_data, alphanumfontSpriteData);
Image menuSprite(Size2(menuSpriteWidth, menuSpriteHeight), menuSpritePaletteColors, menuSpritePaletteAlphas, menuSpritePixelData, menuSpriteSpriteData);
Image largeSprite(Size2(largeSpriteWidth, largeSpriteHeight), largeSpritePaletteColors, largeSpritePaletteAlphas, largeSpritePixelData, largeSpriteSpriteData);
Image logoSprite(Size2(logoSpriteWidth, logoSpriteHeight), logoSpritePaletteColors, logoSpritePaletteAlphas, logoSpritePixelData, logoSpriteSpriteData);
