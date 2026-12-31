#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "graphics/xlGraphicsBase.h"
#include "graphics/xlGraphicsAccumulators.h"
#include "media/VideoFrame.h"

class wxPanel;
class xlGraphicsContext;

class SequenceVideoPreview : public GRAPHICS_BASE_CLASS
{
public:
   SequenceVideoPreview(wxPanel *parent);

   virtual ~SequenceVideoPreview();

   void Render( VideoFrame * frame );
   void Clear();
   // The kept frame is out of date: don't paint it again.
   void ForgetFrame() { _hasFrame = false; }

protected:

   void drawFrame( xlGraphicsContext *ctx );

   void reinitTexture( xlGraphicsContext *ctx, int width, int height );

   void deleteTexture();

private:
   void paint( wxPaintEvent& evt );

   xlTexture *_texture;
   int      _texWidth;
   int      _texHeight;
   bool     _hasFrame = false;

   DECLARE_EVENT_TABLE()
};
