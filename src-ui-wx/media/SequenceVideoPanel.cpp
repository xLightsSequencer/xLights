/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "media/SequenceVideoPanel.h"
#include "media/VideoReader.h"

#include <algorithm>

#include "SequenceVideoPreview.h"

//(*InternalHeaders(SequenceVideoPanel)
#include <wx/intl.h>
#include <wx/string.h>
//*)

//(*IdInit(SequenceVideoPanel)
//*)

BEGIN_EVENT_TABLE(SequenceVideoPanel,wxPanel)
	//(*EventTable(SequenceVideoPanel)
	//*)
   EVT_SIZE( SequenceVideoPanel::Resized )
END_EVENT_TABLE()

SequenceVideoPanel::SequenceVideoPanel(wxWindow* parent,wxWindowID id,const wxPoint& pos,const wxSize& size)
   : _path(), _videoReader(), _isValidVideo(false), _videoWidth(0), _videoHeight(0), _videoLength(0), _videoPreview(nullptr)
{
	//(*Initialize(SequenceVideoPanel)
	Create(parent, id, wxDefaultPosition, wxDLG_UNIT(parent,wxSize(160,90)), wxTAB_TRAVERSAL, _T("id"));
	//*)

   _videoPreview = new SequenceVideoPreview( this );
    SetMinSize(wxSize(50, 50));
}

SequenceVideoPanel::~SequenceVideoPanel()
{
	//(*Destroy(SequenceVideoPanel)
	//*)
}

void SequenceVideoPanel::SetMediaPath(const std::string& path)
{
    if (path != _path) {
        _videoReader.reset();
        _videoPreview->Clear();
    }
    _path = path;
    if (!VideoReader::IsVideoFile(path)) {
        _videoReader.reset();
        _videoWidth = 0;
        _videoHeight = 0;
        _videoLength = 0;
        _isValidVideo = false;
        _videoPreview->Clear();
    } else {
        _isValidVideo = true;
    }
}

void SequenceVideoPanel::UpdateVideo( int ms )
{
    if ( !_isValidVideo || !IsShownOnScreen() ) {
        _videoPreview->ForgetFrame();
        return;
    }
    
    if (_videoReader.get() == nullptr) {
        bool isHWAccel = VideoReader::IsHardwareAcceleratedVideo();
        // if using hardware acceleration, keep it in the native BGRA format
        // to avoid some byte reordering, extra copies, etc...
        bool wantsHWType = false;
#ifdef XL_DRAWING_WITH_METAL
        wantsHWType = isHWAccel;
#endif
        
        _videoReader.reset(new VideoReader(_path, 0, 0, true, true, isHWAccel, isHWAccel, wantsHWType));
        if (_videoReader->IsValid()) {
            _videoWidth = _videoReader->GetWidth();
            _videoHeight = _videoReader->GetHeight();
            _videoLength = _videoReader->GetLengthMS();
        } else {
            _isValidVideo = true;
        }
    }

    int clampedTime = std::min( ms, _videoLength );

    VideoFrame *frame = _videoReader->GetNextFrame( clampedTime );
    if ( frame != nullptr ) {
        _videoPreview->Render( frame );
    }
}

void SequenceVideoPanel::Resized( wxSizeEvent& evt )
{
   if ( _videoPreview ) {
      _videoPreview->Move( 0, 0 );
      _videoPreview->SetSize( evt.GetSize() );
   }
}

