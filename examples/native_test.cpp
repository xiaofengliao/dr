#include <cstring>
#include <string>

extern "C" int native_add(int a, int b)
{
    return a + b;
}

extern "C" int native_strlen(const char* text)
{
    if (!text) {
        return 0;
    }

    return static_cast<int>(std::strlen(text));
}

extern "C" const char* native_greet(const char* name)
{
    static thread_local std::string result;
    result = "native hello, ";
    result += name ? name : "";
    return result.c_str();
}

extern "C" double native_scale(double value, double factor)
{
    return value * factor;
}
