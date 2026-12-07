
module.exports = async function (context, req) {
    const readings = context.bindings.readings || [];

    // Get date range from API query parameters
    const from = req.query.from;
    const to = req.query.to;
    const deviceId = req.query.deviceId || "Device ID Here====";

    // Filter readings
    let filteredReadings = readings.filter(r => {
        if (r.deviceId !== deviceId) return false;

        const readingTime = new Date(r.receivedAt).getTime();

        if (from && readingTime < new Date(from).getTime()) {
            return false;
        }

        if (to && readingTime > new Date(to).getTime()) {
            return false;
        }

        return true;
    });

    // Latest readings first
    filteredReadings.sort((a, b) =>
        new Date(b.receivedAt) - new Date(a.receivedAt)
    );

    context.log(
        `S26 History API: Returning ${filteredReadings.length} reading(s)`
    );

    context.res = {
        status: 200,
        headers: {
            "Content-Type": "application/json"
        },
        body: {
            scenario: "Scenario Name Here==",
            deviceId: deviceId,
            count: filteredReadings.length,
            from: from || null,
            to: to || null,
            readings: filteredReadings
        }
    };
};

