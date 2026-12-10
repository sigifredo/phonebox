

// own
#include <QrCode.hpp>

// qt
#include <QStringList>

// std
#include <algorithm>

namespace
{
    constexpr int EccCodewordsPerBlock[41] = {-1, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26, 26, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28};
    constexpr int NumErrorCorrectionBlocks[41] = {-1, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5, 8, 9, 9, 10, 10, 11, 13, 14, 16, 17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49};

    bool bit(long value, int index) { return ((value >> index) & 1) != 0; }

    /// @brief Módulos de datos y de corrección de una versión, sin los de función.
    int numRawDataModules(int version)
    {
        int result = (16 * version + 128) * version + 64;

        if (version >= 2)
        {
            const int numAlign = version / 7 + 2;

            result -= (25 * numAlign - 10) * numAlign - 55;

            if (version >= 7)
                result -= 36;
        }

        return result;
    }

    int numDataCodewords(int version) { return numRawDataModules(version) / 8 - EccCodewordsPerBlock[version] * NumErrorCorrectionBlocks[version]; }

    QList<int> alignmentPositions(int version)
    {
        if (version == 1)
            return {};

        const int numAlign = version / 7 + 2;
        const int size = version * 4 + 17;
        const int step = version == 32 ? 26 : (version * 4 + numAlign * 2 + 1) / (numAlign * 2 - 2) * 2;
        QList<int> result{6};

        for (int pos = size - 7; static_cast<int>(result.size()) < numAlign; pos -= step)
            result.insert(1, pos);

        return result;
    }

    quint8 multiply(quint8 x, quint8 y)
    {
        int z = 0;

        for (int i = 7; i >= 0; --i)
        {
            z = (z << 1) ^ ((z >> 7) * 0x11D);
            z ^= ((y >> i) & 1) * x;
        }

        return static_cast<quint8>(z);
    }

    QByteArray divisor(int degree)
    {
        QByteArray result(degree, '\0');
        quint8 root = 1;

        result[degree - 1] = 1;

        for (int i = 0; i < degree; ++i)
        {
            for (int j = 0; j < degree; ++j)
            {
                result[j] = static_cast<char>(multiply(static_cast<quint8>(result[j]), root));

                if (j + 1 < degree)
                    result[j] = static_cast<char>(static_cast<quint8>(result[j]) ^ static_cast<quint8>(result[j + 1]));
            }

            root = multiply(root, 0x02);
        }

        return result;
    }

    QByteArray remainder(const QByteArray &data, const QByteArray &divisor)
    {
        QByteArray result(divisor.size(), '\0');

        for (const char b : data)
        {
            const quint8 factor = static_cast<quint8>(b) ^ static_cast<quint8>(result[0]);

            result.remove(0, 1);
            result.append('\0');

            for (int i = 0; i < divisor.size(); ++i)
                result[i] = static_cast<char>(static_cast<quint8>(result[i]) ^ multiply(static_cast<quint8>(divisor[i]), factor));
        }

        return result;
    }

    /// @brief Parte los datos en bloques, les calcula la corrección de errores y los entrelaza.
    QByteArray addEccAndInterleave(const QByteArray &data, int version)
    {
        const int numBlocks = NumErrorCorrectionBlocks[version];
        const int blockEccLen = EccCodewordsPerBlock[version];
        const int rawCodewords = numRawDataModules(version) / 8;
        const int numShortBlocks = numBlocks - rawCodewords % numBlocks;
        const int shortBlockLen = rawCodewords / numBlocks;
        const QByteArray gen = divisor(blockEccLen);
        QList<QByteArray> blocks;
        int k = 0;

        for (int i = 0; i < numBlocks; ++i)
        {
            QByteArray block = data.mid(k, shortBlockLen - blockEccLen + (i < numShortBlocks ? 0 : 1));

            k += static_cast<int>(block.size());

            const QByteArray ecc = remainder(block, gen);

            if (i < numShortBlocks)
                block.append('\0');

            block.append(ecc);
            blocks.append(block);
        }

        QByteArray result;

        for (int i = 0; i < blocks[0].size(); ++i)
            for (int j = 0; j < blocks.size(); ++j)
                if (i != shortBlockLen - blockEccLen || j >= numShortBlocks)
                    result.append(blocks[j][i]);

        return result;
    }
} // namespace

bool QrCode::dark(int x, int y) const { return x >= 0 && y >= 0 && x < size() && y < size() && modules_[y][x]; }

QrCode QrCode::encode(const QString &text)
{
    const QByteArray bytes = text.toUtf8();
    QrCode qr;
    int version = 1;
    int dataBits = 0;

    for (; version <= 40; ++version)
    {
        dataBits = 4 + (version < 10 ? 8 : 16) + static_cast<int>(bytes.size()) * 8;

        if (dataBits <= numDataCodewords(version) * 8)
            break;
    }

    if (version > 40)
        return qr;

    // Modo bytes (0100), cuenta de caracteres y datos, hasta llenar los codewords con terminador y relleno.
    QList<bool> bits;
    const auto append = [&bits](long value, int count)
    {
        for (int i = count - 1; i >= 0; --i)
            bits.append(bit(value, i));
    };

    append(0x4, 4);
    append(bytes.size(), version < 10 ? 8 : 16);

    for (const char b : bytes)
        append(static_cast<quint8>(b), 8);

    const int capacity = numDataCodewords(version) * 8;

    append(0, static_cast<int>(std::min<qsizetype>(4, capacity - bits.size())));
    append(0, static_cast<int>((8 - bits.size() % 8) % 8));

    for (int pad = 0xEC; bits.size() < capacity; pad ^= 0xEC ^ 0x11)
        append(pad, 8);

    QByteArray data(static_cast<int>(bits.size() / 8), '\0');

    for (qsizetype i = 0; i < bits.size(); ++i)
        if (bits[i])
            data[i >> 3] = static_cast<char>(static_cast<quint8>(data[i >> 3]) | (1 << (7 - (i & 7))));

    qr.version_ = version;

    const int n = version * 4 + 17;

    qr.modules_ = QList<QList<bool>>(n, QList<bool>(n, false));
    qr.reserved_ = QList<QList<bool>>(n, QList<bool>(n, false));
    qr.drawFunctionPatterns();
    qr.drawCodewords(addEccAndInterleave(data, version));

    // Se elige la máscara que menos penaliza; la información de formato se redibuja con ella.
    int best = 0;
    long bestPenalty = -1;

    for (int mask = 0; mask < 8; ++mask)
    {
        qr.applyMask(mask);
        qr.drawFormatBits(mask);

        const long penalty = qr.penalty();

        if (bestPenalty < 0 || penalty < bestPenalty)
        {
            best = mask;
            bestPenalty = penalty;
        }

        qr.applyMask(mask); // deshace la máscara
    }

    qr.applyMask(best);
    qr.drawFormatBits(best);

    return qr;
}

int QrCode::size() const { return static_cast<int>(modules_.size()); }

QString QrCode::toSvg(int scale) const
{
    const int border = 4;
    const int n = size();
    const int side = (n + border * 2) * scale;
    QStringList rects;

    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            if (modules_[y][x])
                rects.append(QStringLiteral("M%1,%2h%3v%3h-%3z").arg((x + border) * scale).arg((y + border) * scale).arg(scale));

    return QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 %1 %1\" shape-rendering=\"crispEdges\"><rect width=\"100%\" height=\"100%\" fill=\"#ffffff\"/><path d=\"%2\" fill=\"#000000\"/></svg>").arg(side).arg(rects.join(QString()));
}

int QrCode::version() const { return version_; }

void QrCode::applyMask(int mask)
{
    const int n = size();

    for (int y = 0; y < n; ++y)
    {
        for (int x = 0; x < n; ++x)
        {
            bool invert = false;

            switch (mask)
            {
            case 0: invert = (x + y) % 2 == 0; break;
            case 1: invert = y % 2 == 0; break;
            case 2: invert = x % 3 == 0; break;
            case 3: invert = (x + y) % 3 == 0; break;
            case 4: invert = (x / 3 + y / 2) % 2 == 0; break;
            case 5: invert = x * y % 2 + x * y % 3 == 0; break;
            case 6: invert = (x * y % 2 + x * y % 3) % 2 == 0; break;
            default: invert = ((x + y) % 2 + x * y % 3) % 2 == 0; break;
            }

            if (!reserved_[y][x] && invert)
                modules_[y][x] = !modules_[y][x];
        }
    }
}

void QrCode::drawCodewords(const QByteArray &codewords)
{
    const int n = size();
    qsizetype i = 0;

    for (int right = n - 1; right >= 1; right -= 2)
    {
        if (right == 6)
            right = 5;

        for (int vert = 0; vert < n; ++vert)
        {
            for (int j = 0; j < 2; ++j)
            {
                const int x = right - j;
                const bool upward = ((right + 1) & 2) == 0;
                const int y = upward ? n - 1 - vert : vert;

                if (!reserved_[y][x] && i < codewords.size() * 8)
                {
                    modules_[y][x] = bit(static_cast<quint8>(codewords[i >> 3]), 7 - static_cast<int>(i & 7));
                    ++i;
                }
            }
        }
    }
}

void QrCode::drawFormatBits(int mask)
{
    // Corrección M: bits 00. Código BCH(15,5) y máscara 0x5412.
    const int data = (0 << 3) | mask;
    int rem = data;

    for (int i = 0; i < 10; ++i)
        rem = (rem << 1) ^ ((rem >> 9) * 0x537);

    const int bits = ((data << 10) | rem) ^ 0x5412;
    const int n = size();

    for (int i = 0; i <= 5; ++i)
        setFunction(8, i, bit(bits, i));

    setFunction(8, 7, bit(bits, 6));
    setFunction(8, 8, bit(bits, 7));
    setFunction(7, 8, bit(bits, 8));

    for (int i = 9; i < 15; ++i)
        setFunction(14 - i, 8, bit(bits, i));

    for (int i = 0; i < 8; ++i)
        setFunction(n - 1 - i, 8, bit(bits, i));

    for (int i = 8; i < 15; ++i)
        setFunction(8, n - 15 + i, bit(bits, i));

    setFunction(8, n - 8, true);
}

void QrCode::drawFunctionPatterns()
{
    const int n = size();

    for (int i = 0; i < n; ++i)
    {
        setFunction(6, i, i % 2 == 0);
        setFunction(i, 6, i % 2 == 0);
    }

    const auto finder = [this, n](int cx, int cy)
    {
        for (int dy = -4; dy <= 4; ++dy)
        {
            for (int dx = -4; dx <= 4; ++dx)
            {
                const int dist = std::max(std::abs(dx), std::abs(dy));
                const int x = cx + dx;
                const int y = cy + dy;

                if (x >= 0 && x < n && y >= 0 && y < n)
                    setFunction(x, y, dist != 2 && dist != 4);
            }
        }
    };

    finder(3, 3);
    finder(n - 4, 3);
    finder(3, n - 4);

    const QList<int> positions = alignmentPositions(version_);
    const int count = static_cast<int>(positions.size());

    for (int i = 0; i < count; ++i)
    {
        for (int j = 0; j < count; ++j)
        {
            // Las esquinas ya tienen un patrón de búsqueda.
            if ((i == 0 && j == 0) || (i == 0 && j == count - 1) || (i == count - 1 && j == 0))
                continue;

            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx)
                    setFunction(positions[i] + dx, positions[j] + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
        }
    }

    drawFormatBits(0);
    drawVersion();
}

void QrCode::drawVersion()
{
    if (version_ < 7)
        return;

    int rem = version_;

    for (int i = 0; i < 12; ++i)
        rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);

    const long bits = (static_cast<long>(version_) << 12) | rem;
    const int n = size();

    for (int i = 0; i < 18; ++i)
    {
        const int a = n - 11 + i % 3;
        const int b = i / 3;

        setFunction(a, b, bit(bits, i));
        setFunction(b, a, bit(bits, i));
    }
}

long QrCode::penalty() const
{
    const int n = size();
    long result = 0;

    // Regla 1: rachas de 5 o más módulos iguales, por filas y por columnas.
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int a = 0; a < n; ++a)
        {
            int run = 1;

            for (int b = 1; b < n; ++b)
            {
                const bool same = pass == 0 ? modules_[a][b] == modules_[a][b - 1] : modules_[b][a] == modules_[b - 1][a];

                run = same ? run + 1 : 1;

                if (run == 5)
                    result += 3;
                else if (run > 5)
                    result += 1;
            }
        }
    }

    // Regla 2: bloques de 2x2 del mismo color.
    for (int y = 0; y + 1 < n; ++y)
        for (int x = 0; x + 1 < n; ++x)
            if (modules_[y][x] == modules_[y][x + 1] && modules_[y][x] == modules_[y + 1][x] && modules_[y][x] == modules_[y + 1][x + 1])
                result += 3;

    // Regla 3: patrones parecidos a un buscador (1011101 con 4 claros a un lado).
    static const bool pattern[11] = {true, false, true, true, true, false, true, false, false, false, false};

    for (int pass = 0; pass < 2; ++pass)
    {
        for (int a = 0; a < n; ++a)
        {
            for (int b = 0; b + 11 <= n; ++b)
            {
                bool forward = true;
                bool backward = true;

                for (int k = 0; k < 11; ++k)
                {
                    const bool v = pass == 0 ? modules_[a][b + k] : modules_[b + k][a];

                    forward = forward && v == pattern[k];
                    backward = backward && v == pattern[10 - k];
                }

                if (forward || backward)
                    result += 40;
            }
        }
    }

    // Regla 4: equilibrio entre oscuros y claros.
    long darkCount = 0;

    for (const QList<bool> &row : modules_)
        for (const bool v : row)
            darkCount += v ? 1 : 0;

    const long total = static_cast<long>(n) * n;
    const long k = (std::labs(darkCount * 20 - total * 10) + total - 1) / total - 1;

    return result + k * 10;
}

void QrCode::setFunction(int x, int y, bool dark)
{
    modules_[y][x] = dark;
    reserved_[y][x] = true;
}
