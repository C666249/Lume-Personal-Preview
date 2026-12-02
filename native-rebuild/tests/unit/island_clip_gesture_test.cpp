#include "core/dynamic_island/clipboard_gesture.h"
#include <cstdlib>
#include <iostream>
using lume::dynamic_island::ClipboardGesture;
void Check(bool value,const char* why){if(!value){std::cerr<<why<<'\n';std::exit(1);}}
int main(){
    ClipboardGesture gesture;
    gesture.Begin(17,1000,20,30);
    Check(gesture.Move(1100,22,31,5,5)==ClipboardGesture::Intent::None,"pointer jitter keeps single-click behavior");
    Check(gesture.Id()==17,"gesture binds to an immutable history identity");
    Check(gesture.Move(1199,25,30,5,5)==ClipboardGesture::Intent::Reorder,"early drag still reorders");
    Check(gesture.Move(1800,80,40,5,5)==ClipboardGesture::Intent::Reorder,"holding after reorder does not export another entry");
    gesture.Begin(18,2000,20,30);
    Check(gesture.Move(2200,25,30,5,5)==ClipboardGesture::Intent::Export,"default response is exactly 200 ms");
    Check(gesture.Move(2500,200,300,5,5)==ClipboardGesture::Intent::Export,"export stays selected");
    gesture.Reset();
    Check(!gesture.Id()&&gesture.Move(9000,200,300,5,5)==ClipboardGesture::Intent::None,"capture loss/cancel removes pending intent");
    gesture.Begin(19,3000,20,30);
    Check(gesture.Move(3600,21,31,5,5)==ClipboardGesture::Intent::None,"long hold alone does not start an OLE loop");
    gesture.Begin(20,3700,20,30);
    Check(gesture.Move(3800,26,30,5,5)==ClipboardGesture::Intent::Reorder,"a new press resets the old hold duration");
    gesture.Begin(21,4000,20,30,800);
    Check(gesture.Move(4799,26,30,5,5)==ClipboardGesture::Intent::Reorder,"custom hold duration is honored");
    gesture.Begin(22,5000,20,30,50);
    Check(gesture.Move(5050,26,30,5,5)==ClipboardGesture::Intent::Export,"minimum custom duration works");
    std::cout<<"Clipboard long-press intent regressions passed\n";
}
