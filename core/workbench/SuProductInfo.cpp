// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProductInfo.h"

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
SuProductInfo& productInfo()
{
    static SuProductInfo info;
    return info;
}
} // namespace

namespace SuProduct
{

const SuProductInfo& info()
{
    return productInfo();
}

void setInfo(SuProductInfo info)
{
    productInfo() = std::move(info);
}

} // namespace SuProduct

QT_END_NAMESPACE
