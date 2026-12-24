#include "engine/assets.h"

#include "generated/allGameAlphaSprite.h"
#include "generated/allGameSprite.h"
#include "generated/alphanumfont.h"
#include "generated/logoSprite.h"
#include "generated/menuSprite.h"

Image alphanumfont(Size2(alphanumfont_img_width, alphanumfont_img_height), alphanumfontPaletteColors, alphanumfontPaletteAlphas, alphanumfont_pixel_data, alphanumfontSpriteData);
Image allGameAlphaSprite(Size2(allGameAlphaSpriteWidth, allGameAlphaSpriteHeight), allGameAlphaSpritePaletteColors, allGameAlphaSpritePaletteAlphas, allGameAlphaSpritePixelData, allGameAlphaSpriteSpriteData);
Image menuSprite(Size2(menuSpriteWidth, menuSpriteHeight), menuSpritePaletteColors, menuSpritePaletteAlphas, menuSpritePixelData, menuSpriteSpriteData);
Image logoSprite(Size2(logoSpriteWidth, logoSpriteHeight), logoSpritePaletteColors, logoSpritePaletteAlphas, logoSpritePixelData, logoSpriteSpriteData);
Image allGameSprite(Size2(allGameSpriteWidth, allGameSpriteHeight), allGameSpritePixelData, allGameSpriteSpriteData);
