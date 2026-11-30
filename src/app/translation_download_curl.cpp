// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/translation_download.h"
#include <curl/curl.h>
#include <memory>

namespace psmodern::app {
namespace {
size_t receive(char* data,size_t size,size_t count,void* state) {
    auto& download=*static_cast<TranslationDownload*>(state);
    try {
        download.append({reinterpret_cast<const unsigned char*>(data),size*count});
        return size*count;
    } catch (...) { return 0; } // Abort the transfer without unwinding through libcurl.
}
int progress(void* state,curl_off_t,curl_off_t,curl_off_t,curl_off_t) {
    return static_cast<TranslationDownload*>(state)->stopped() ? 1 : 0;
}
}
void fetch_translation(TranslationDownload& download) {
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> request(curl_easy_init(),curl_easy_cleanup);
    if (!request) throw std::runtime_error("Cannot open translation HTTPS session.");
    auto set=[&](CURLoption option,auto value) {
        if (curl_easy_setopt(request.get(),option,value)!=CURLE_OK) throw std::runtime_error("Cannot configure translation HTTPS request.");
    };
    set(CURLOPT_URL,translation_source_url);
    set(CURLOPT_NOSIGNAL,1L);
    set(CURLOPT_CONNECTTIMEOUT,10L);
    set(CURLOPT_TIMEOUT,180L);
    set(CURLOPT_LOW_SPEED_LIMIT,1L);
    set(CURLOPT_LOW_SPEED_TIME,10L);
    set(CURLOPT_FAILONERROR,1L);
    set(CURLOPT_WRITEFUNCTION,receive);
    set(CURLOPT_WRITEDATA,&download);
    set(CURLOPT_XFERINFOFUNCTION,progress);
    set(CURLOPT_XFERINFODATA,&download);
    set(CURLOPT_NOPROGRESS,0L);
    const auto result=curl_easy_perform(request.get());
    if (result!=CURLE_OK) throw std::runtime_error(curl_easy_strerror(result));
    long status=0;
    curl_easy_getinfo(request.get(),CURLINFO_RESPONSE_CODE,&status);
    if (status!=200) throw std::runtime_error("Translation download returned HTTP "+std::to_string(status));
}
}
