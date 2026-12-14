/**
 * @file args/argument.cpp
 * @brief ArgumentArray operations
 *
 * Implementation of the ArgumentArray interface defined in IEEE 1451.0-2024
 * Section 12.3.1.7-14.
 *
 * An ArgumentArray works as a sparse array.
 * Physically it is a dense array (data[0] .. data[length-1]), but each
 * Argument carries its own index, so logical indices may have gaps.
 */
#include <args/argument.h>
#include <args/error_codes.h>
#include <string.h>

namespace IEEE1451Dot0 {
namespace Args {

UInt16 ArgumentArray::getByName(_String name, Argument *reference) const {
    if (name.data == nullptr || reference == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    for (UInt16 i = 0; i < length; i++) {
        if (data[i].name.data != nullptr &&
            data[i].name.length == name.length &&
            memcmp(data[i].name.data, name.data, name.length) == 0) {
            *reference = data[i];
            return ERROR_CODE_SUCCESS;
        }
    }

    return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
}

UInt16 ArgumentArray::getByIndex(UInt16 index, Argument *reference) const {
    if (reference == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    for (UInt16 i = 0; i < length; i++) {
        if (data[i].index == index) {
            *reference = data[i];
            return ERROR_CODE_SUCCESS;
        }
    }

    return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
}

UInt16 ArgumentArray::putByName(_String name, Argument value) {
    if (name.data == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    // Overwrite an existing entry with the same name
    for (UInt16 i = 0; i < length; i++) {
        if (data[i].name.data != nullptr &&
            data[i].name.length == name.length &&
            memcmp(data[i].name.data, name.data, name.length) == 0) {
            value.name = name;
            data[i] = value;
            return ERROR_CODE_SUCCESS;
        }
    }

    // Otherwise append a new entry
    if (length >= capacity) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }

    value.name   = name;
    data[length] = value;
    length++;
    return ERROR_CODE_SUCCESS;
}

UInt16 ArgumentArray::putByIndex(UInt16 index, Argument value) {
    // Overwrite an existing entry with the same index
    for (UInt16 i = 0; i < length; i++) {
        if (data[i].index == index) {
            value.index = index;
            data[i]     = value;
            return ERROR_CODE_SUCCESS;
        }
    }

    // Otherwise append a new entry
    if (length >= capacity) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }

    value.index  = index;
    data[length] = value;
    length++;
    return ERROR_CODE_SUCCESS;
}

UInt16 ArgumentArray::stringToIndex(_String name, UInt16 *index) const {
    if (name.data == nullptr || index == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    for (UInt16 i = 0; i < length; i++) {
        if (data[i].name.data != nullptr &&
            data[i].name.length == name.length &&
            memcmp(data[i].name.data, name.data, name.length) == 0) {
            *index = data[i].index;
            return ERROR_CODE_SUCCESS;
        }
    }

    return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
}

UInt16 ArgumentArray::getNames(StringArray *names) const {
    if (names == nullptr || names->data == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    if (names->length < length) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }

    for (UInt16 i = 0; i < length; i++) {
        names->data[i] = data[i].name;
    }
    names->length = length;

    return ERROR_CODE_SUCCESS;
}

UInt16 ArgumentArray::getIndexes(UInt16Array *indexes) const {
    if (indexes == nullptr || indexes->data == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    if (indexes->length < length) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }

    for (UInt16 i = 0; i < length; i++) {
        indexes->data[i] = data[i].index;  // Return the logical index
    }
    indexes->length = length;

    return ERROR_CODE_SUCCESS;
}

UInt16 ArgumentArray::size() const {
    return length;
}

} // namespace Args
} // namespace IEEE1451Dot0