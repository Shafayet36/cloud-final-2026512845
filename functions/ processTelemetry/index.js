
module.exports = async function (context, eventHubMessages) {
    const docs = [];

    eventHubMessages.forEach((message, i) => {
        let data = message;

        if (typeof data === 'string') {
            try {
                data = JSON.parse(data);
            } catch (err) {
                context.log.error('Not valid JSON, skipped:', message);
                return;
            }
        }

        const props =
            (context.bindingData.systemPropertiesArray || [])[i] || {};

        const deviceId =
            data.deviceId ||
            props['iothub-connection-device-id'] ||
            'unknown';

        const temperature = Number(data.temperature);
        const humidity = Number(data.humidity);

        // Validate sensor readings
        if (!Number.isFinite(temperature) ||
            !Number.isFinite(humidity)) {
            context.log.error('Invalid temperature/humidity:', data);
            return;
        }

        // S26 Discomfort Index (KMA)
        const discomfortIndex = Number((
            0.81 * temperature +
            0.01 * humidity * (0.99 * temperature - 14.3) +
            46.3
        ).toFixed(2));

        // S26 status bands
        let status;

        if (discomfortIndex < 68) {
            status = "FRESH";
        } else if (discomfortIndex < 75) {
            status = "PLEASANT";
        } else if (discomfortIndex < 80) {
            status = "HUMID";
        } else {
            status = "OPPRESSIVE";
        }

        const doc = {
            id: `${context.invocationId}-${i}`,
            deviceId: deviceId,
            scenario: "S26",
            temperature: temperature,
            humidity: humidity,
            discomfortIndex: discomfortIndex,
            status: status,
            highTemp: temperature > 30,
            receivedAt: new Date().toISOString()
        };

        docs.push(doc);
    });

    // Save readings to Cosmos DB
    context.bindings.outputDocuments = docs;

    // Broadcast readings to SignalR dashboard
    context.bindings.signalRMessages = docs.map(doc => ({
        target: "newReading",
        arguments: [{
            deviceId: doc.deviceId,
            scenario: doc.scenario,
            temperature: doc.temperature,
            humidity: doc.humidity,
            discomfortIndex: doc.discomfortIndex,
            status: doc.status,
            highTemp: doc.highTemp,
            receivedAt: doc.receivedAt
        }]
    }));

    context.log(
        `S26: Saved and broadcast ${docs.length} reading(s)`
    );
};

