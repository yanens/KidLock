#include "../../src/app/application/pin.h"
#include <iostream>
using namespace kidlock;
int main() {
    int failures=0;
    auto check=[&](bool value,const char* what) { if (!value) { ++failures; std::cerr<<"failed: "<<what<<"\n"; } };
    check(ValidPin(L"1234") && ValidPin(L"12345678"),"4 and 8 digits are valid");
    check(!ValidPin(L"123") && !ValidPin(L"123456789") && !ValidPin(L"12a4") && !ValidPin(L""),"invalid PINs rejected");
    const auto record=CreatePin(L"2468");
    check(record.iterations==pinIterations,"iteration count");
    check(VerifyPin(record,L"2468"),"correct PIN verifies");
    check(!VerifyPin(record,L"2469") && !VerifyPin(record,L"24680") && !VerifyPin(record,L"abc"),"wrong PIN fails");
    const auto other=CreatePin(L"2468");
    check(other.salt!=record.salt && other.hash!=record.hash,"random salt per PIN");
    PinSalt zero{};
    check(DerivePin(L"1234",zero,10000)==DerivePin(L"1234",zero,10000),"derivation is deterministic");
    check(DerivePin(L"1234",zero,10000)!=DerivePin(L"1235",zero,10000),"derivation depends on the PIN");
    PinHash a{},b{}; b[31]=1;
    check(ConstantTimeEqual(a,a) && !ConstantTimeEqual(a,b),"constant-time comparison");
    // Bounded throttle: three free attempts, then 5 s doubling to a 60 s cap, never permanent.
    PinThrottle throttle;
    for (int i=0;i<2;++i) throttle.Failure(1000);
    check(throttle.WaitSeconds(1000)==0,"first failures are free");
    throttle.Failure(1000); check(throttle.WaitSeconds(1000)==5,"third failure waits 5 s");
    throttle.Failure(7000); check(throttle.WaitSeconds(7000)==10,"delay doubles");
    for (int i=0;i<10;++i) throttle.Failure(100000);
    check(throttle.WaitSeconds(100000)==60,"delay is capped at 60 s");
    check(throttle.WaitSeconds(160000)==0,"no permanent lockout");
    throttle.Success(); check(throttle.failures()==0 && throttle.WaitSeconds(0)==0,"success resets");
    // Entry buffer: digits only, bounded, wiped.
    PinBuffer buffer;
    for (wchar_t ch:{L'1',L'x',L'2',L'3',L'4',L'5',L'6',L'7',L'8',L'9'}) buffer.Add(ch);
    check(buffer.size()==8 && buffer.view()==L"12345678","buffer is bounded and digits only");
    buffer.Back(); check(buffer.view()==L"1234567","backspace");
    buffer.Clear(); check(buffer.size()==0,"clear");
    check(DigitFromKey('7')==L'7' && DigitFromKey(VK_NUMPAD3)==L'3' && DigitFromKey('A')==0 && DigitFromKey(VK_LWIN)==0,"digit keys");
    // Storage: DPAPI-protected, no plaintext, unreadable files are reported and never trusted.
    const auto directory=DataDirectory()/(L"pin-test-"+std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directories(directory);
    PinStore store(directory);
    PinRecord loaded{};
    check(store.Load(loaded)==PinState::Absent,"absent before save");
    store.Save(record);
    check(store.Load(loaded)==PinState::Present && VerifyPin(loaded,L"2468"),"round trip");
    const auto bytes=ReadBoundedText(store.path(),4096);
    check(bytes.find("2468")==std::string::npos && bytes.find("KidLockPin")==std::string::npos,"file is not plaintext");
    AtomicWriteText(store.path(),"KidLockPin 1 120000 00 00\n");
    check(store.Load(loaded)==PinState::Unreadable,"unprotected file is rejected");
    store.Remove(); check(store.Load(loaded)==PinState::Absent,"remove");
    if (failures) std::cerr<<failures<<" PIN checks failed\n";
    return failures?1:0;
}
