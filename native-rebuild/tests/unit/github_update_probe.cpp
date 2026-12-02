#include "platform/windows/application_settings/application_settings_ports.h"
#include <iostream>
using namespace lume::application_settings;
namespace windows=lume::platform::windows;
int main(int argc,char** argv){
    Cancellation cancel;
    const auto transport=windows::CreateApplicationUpdateTransport(false);
    const auto response=transport->Fetch(cancel);
    if(!response.error.empty()){std::cerr<<response.error<<'\n';return 1;}
    const auto current=EvaluateManifest(response.body);
    if(!current.error.empty()){std::cerr<<current.error<<'\n';return 2;}
    std::cout<<"GitHub check: "<<current.update.status<<" latest="<<current.update.version<<" local="<<CurrentVersion<<'\n';
    if(argc<2||std::string(argv[1])!="--download")return 0;
    const auto release=EvaluateGitHubRelease(response.body,"1.1.5.0");
    if(release.update.status!="available"){std::cerr<<release.error<<'\n';return 3;}
    const auto installer=windows::CreateApplicationUpdateInstaller(false);
    const auto prepared=installer->Download(release,cancel,[](int percent){if(percent%25==0)std::cout<<"Download "<<percent<<"%\n";});
    if(!prepared.error.empty()){std::cerr<<prepared.error<<'\n';return 4;}
    if(!windows::VerifyApplicationUpdateFile(prepared.path,release)){std::cerr<<"verification failed\n";return 5;}
    std::cout<<"PASS native GitHub download, size and SHA256; installer was not launched\n";
}
